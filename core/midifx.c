/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* The MIDI effect zone (docs/DEVICES-PLAN.md 1.1, 2): a track's notes pass its MIDI effects, in order, between
 * whatever plays them (its sequencer, the pads, MIDI in, another track's notes) and its instrument; what leaves the
 * last is what the instrument, the tracks its notes also play and its notes out as MIDI are given (seq.c,
 * q_deliver). A clip records what was played, before the zone.
 *
 * The zone keeps, at each place, which notes each note that came in put out, so that when it ends they end: a
 * device that changes a pitch or adds notes need not keep count itself (as OMX-27's note groups do). At its end it
 * counts how many times each pitch sounds, so that two notes that become the same pitch sound until both have ended.
 * A track whose zone is empty, or holds only devices switched off, passes its notes as it always did.
 *
 * A device from outside (device.h, fd_miclass; docs/M0-AUDIT.md 806) is given what came to its place once a stretch,
 * in z_tick, and what it answers goes on from there. The notes it plays are its own, as an arp's are.
 *
 * All of it is the audio thread's, as the sequencer is; nothing allocates. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "core.h"
#include "glide.h"
#include "device.h"
#include "griii_maps.h"


#define NPAIR 64
#define ZIN_SELF 200                                    /* a note a device played by itself (z_tick): no note that came in ends it */
/* a note into a place and one it put out: n times (the same note can come in again while it sounds, from two keys
 * a device before took to one pitch); ev: the note in that last put it out, so one note puts a pitch out once.
 * to: the place it went on to; jat, jto: past place jat it goes on at jto (a SELECT's lane) */
typedef struct { uint8_t in, out, to, jat, jto, n; uint32_t ev; } zpair;
typedef struct {
    uint64_t st[FD_ZST / 8];                            /* the device's own state */
    zpair pr[NPAIR];                                    /* which notes each note into it put out */
    int npr;
    uint8_t straight;                                   /* the last note into it came straight into the zone, through no other effect */
    uint8_t kind;                                       /* the kind its state is of: another kind there begins with nothing */
    uint8_t rres, rcount;                               /* its last CHANCE roll (1 hit, 2 miss, 0 none) and how many (z_view, 48 and 49) */
    int8_t lclip;                                       /* the last note begun into it: its clip and step (-1: a key), whose */
    int16_t lstep;                                      /* locks its ends and its clock keep (what a step locks lasts its note) */
} zslot;
static zslot Z[FD_NT][FD_NMFX];
/* the far end: how many times each pitch sounds out of it, and everywhere it was sent (its end goes to all of them) */
static uint8_t ZC[FD_NT][128], ZOWN[FD_NT][128], ZOUT[FD_NT][128];
static uint8_t ZFAR[FD_NT][128];
/* what the instrument, and the synth out there, were struck at for a pitch, where that is another key, plus one: a note that glided here, or one struck
 * beside its key (core/glide.c). g_off: how many of a track's pitches are so */
static uint8_t ZK[FD_NT][128], g_off[FD_NT];
static int key_of(int t, int p) { return ZK[t][p] ? ZK[t][p] - 1 : p; }
static void set_key(int t, int p, int key)
{
    const int was = ZK[t][p] != 0;
    ZK[t][p] = (uint8_t)(key == p ? 0 : key + 1);
    g_off[t] = (uint8_t)(g_off[t] + (key != p) - was);
}
static uint32_t g_rng = 0x2545f491u, g_ev;
/* Each note's own bend and pressure (docs/M0-AUDIT.md 807). A MIDI effect from outside that takes them (FD_TAKE_EACH) has fifteen channels for the notes it
 * puts out; each is a place in its track's row, 16 a MIDI effect's place, and a note carries its place's number (ch; 0 none) from there to the instrument.
 * key: a hand's note, the key it was played on plus one, whose pressure is its own. ZW: which each pitch that came into a place has, so that what an
 * effect of the engine's own makes of a note has it too, whatever that effect knows of it (z_put, who_of) */
typedef struct { uint8_t ch, key, up; } zown;             /* up: that note has ended */
static zown ZW[FD_NT][FD_NMFX][128];
_Static_assert(FD_SEQCH == 16 * FD_NMFX && FD_NEACH == FD_SEQCH + FD_NSEQCH, "a channel of every MIDI effect's place has its place in the row (device.h), and the sequencer's sixteen come after them");
static struct { int bend; uint8_t press; } EV[FD_NT][FD_NEACH];        /* each place's bend (-8192..8191, 0 at rest) and pressure, as it was put out last */
static uint8_t KP[FD_NT][128];                          /* how hard the keys of the hand's notes are pressed */
#define EACH_SEMIS 48.0f                                /* a note's bend either way: MPE's own range */
static int g_held[FD_NT];                               /* how many pitches each track sounds out of its far end, for its modulators */
/* who but the track's own clip holds each key down, on its way in: a bit a track whose notes play this one, then the pads and MIDI in. A clip's key that goes
 * up while one of them has it down leaves it down (docs/M0-AUDIT.md 815) */
static uint16_t ZH[FD_NT][128];
static uint16_t held_by(int from) { return (uint16_t)(1u << (from >= ZF_TRACK && from < ZF_SLOT ? from - ZF_TRACK : from == ZF_MIDI ? FD_NT + 1 : FD_NT)); }

/* lane: a SELECT's choice for what it puts out next (-1: none); jat, jto: what comes out of place jat goes on at jto.
 * ev: the note in being acted on. entry: the note has just come into the zone. quiet: an end that only forgets (a slide) */
struct fd_zout { int t, s, own, out; unsigned fars; uint8_t in; int8_t lane; uint8_t jat, jto, entry, quiet, away, land; uint32_t ev; zown who; uint8_t given, of, still, hand; };     /* still: a key's end that somebody else holds down yet (ZH): what it made stays. hand: it is a hand's or another track's, not the clip's. away: where it may go, for a device from outside: AW_*
 * who: whose bend and pressure the note has (below); given: whoever puts it out says so itself; of: the key it was made of, plus one, where neither the note that came in nor its pitch says it
 * land: a note that glided here (z_down): the key it was struck at, plus one. It sounds already */
enum { AW_OWN, AW_FAR, AW_MADE };       /* the track's own; another track's, which stays on this one; one such a device made up, which goes to no track that would send it back */

static uint32_t rnd(void)
{
    g_rng ^= g_rng << 13, g_rng ^= g_rng >> 17, g_rng ^= g_rng << 5;
    return g_rng;
}
/* CHANCE, 0..1: whether a note is acted on. All of it always, none of it never. The place being run keeps how it fell */
static zslot *g_rolling;
/* a key's end that comes while somebody else holds the key down yet (out->still): of the keys an effect keeps, only what it was struck by last goes, and never all of
 * it. The one that ends may have come before the effect did, or be gone already with another's end */
static int last_one(const fd_zout *out, const uint8_t *keys, int n, int p)
{
    int i, more = 0;
    for (i = 0; i < n; i++)
        more += keys[i] == p;
    return out->still && more < 2;
}
static int roll(float ch)
{
    const int hit = ch >= 0.9995f ? 1 : ch <= 0.0005f ? 0 : (float)(rnd() % 10000u) < ch * 10000.0f;
    if (g_rolling)
        g_rolling->rres = (uint8_t)(hit ? 1 : 2), g_rolling->rcount++;
    return hit;
}

static int slot_on(const fd_track *k, int s) { return s >= 0 && s < FD_NMFX && k->mfx[s] != MZ_NONE && !(k->moff >> s & 1) && r_type_mfx(k->mfx[s]); }
int z_active(int t)
{
    const fd_track *k = &P.t[t & (FD_NT - 1)];
    int s;
    if (k->type == TY_AUDIO)
        return 0;
    for (s = 0; s < FD_NMFX; s++)
        if (slot_on(k, s))
            return 1;
    return 0;
}
/* a place's state, of the kind there now: begun again when the kind there has changed */
static zslot *zs(int t, int s)
{
    zslot *z = &Z[t][s];
    const uint8_t kind = P.t[t].mfx[s];
    if (z->kind != kind) {
        const fd_devtype *y = kind ? r_type_mfx(kind) : 0;
        memset(z, 0, sizeof *z);
        z->kind = kind, z->lclip = -1;
        if (y && y->mfx && y->mfx->reset)
            y->mfx->reset(z->st);
    }
    return z;
}

/* a device's values for this note: its own, with what the note's step locks (docs/DEVICES-PLAN.md 1.1) */
static void vals(int t, int s, const fd_znote *n, float *v)
{
    const fd_track *k = &P.t[t];
    memcpy(v, k->mfxp[s], sizeof k->mfxp[s]);
    md_mod(t, k->id_mfx[s], v, FD_INSP);                /* where the track's modulators have them now (docs/DEVICES-PLAN.md 1.2); a lock over that */
    if (n->clip >= 0 && n->clip < FD_NCA && k->id_mfx[s]) {
        const fd_clip *c = &k->clip[n->clip];
        fd_lock ek[FD_NL];
        const int en = c->nl ? m_locks_at(c, n->step, ek, 1) : 0;
        int i;
        for (i = 0; i < en; i++)
            if (ek[i].inst == k->id_mfx[s] && ek[i].param < FD_INSP)
                v[ek[i].param] = ek[i].v;
    }
}

/* what the last note begun into a place locks, for its end and for its clock */
static void lvals(int t, int s, float *v)
{
    fd_znote n;
    memset(&n, 0, sizeof n);
    n.clip = Z[t][s].lclip, n.step = Z[t][s].lstep;
    vals(t, s, &n, v);
}
/* the SELECT whose lanes place s is in: what comes out of s goes on past them (jto); 255 none */
static int lane_end(const fd_track *k, int s)
{
    int q;
    for (q = s - 1; q >= 0; q--)
        if (slot_on(k, q) && k->mfx[q] == MZ_SELECT) {
            int c = (int)lroundf(k->mfxp[q][1]);
            c = c > FD_NMFX - 1 - q ? FD_NMFX - 1 - q : c;
            if (c >= 1 && s <= q + c)
                return q + 1 + c;
        }
    return 255;
}

static void pass(fd_zout *ctx, int s, const fd_znote *n);
/* the far end: the instrument, the other tracks, MIDI out. Every note of a track comes here, through its MIDI effects
 * or past an empty zone, so the track always knows what sounds and where it went */
static void fin(fd_zout *ctx, const fd_znote *n)
{
    const int t = ctx->t, p = n->pitch & 127;
    uint8_t *c = &ZC[t][p];
    int key = p, ch = ctx->who.ch;
    if (n->vel && ctx->land) {                          /* it sounds already, struck at another key */
        if (*c) {
            q_deliver(t, p, key_of(t, p), 0, -1, 0, 0, ZOWN[t][p], ZFAR[t][p], ZOUT[t][p]);
            gl_unkey(t, md_each_of(t, key_of(t, p)));
            g_held[t] -= g_held[t] > 0;
        }
        *c += *c < 255, ZOWN[t][p] |= (uint8_t)ctx->own, ZOUT[t][p] |= (uint8_t)ctx->out;
        set_key(t, p, ctx->land - 1);
        d_note_went(t, ctx->land - 1, p);
        return;
    }
    if (n->vel) {
        const int was = *c, slide = n->slide && !(was && ch >= FD_SEQCH);      /* (a shaped note is struck on a pitch that sounds, as in seq.c: here a MIDI effect brought it there) */
        if (*c && !slide) {                             /* the same pitch again: what sounds ends first, one key one note */
            q_deliver(t, p, key_of(t, p), 0, -1, 0, 0, ZOWN[t][p], ZFAR[t][p], ZOUT[t][p]);
            ZOWN[t][p] = ZOUT[t][p] = ZFAR[t][p] = 0;   /* (.. everywhere: a track the new one does not go to is sent no second end, which would take that track's own) */
        }
        if (*c < 255)                                   /* (a slide onto the pitch sounding is one more maker of it: the note slid from ends after, seq.c) */
            ++*c;
        if (*c > 1 && slide)
            return;                                     /* (a slide onto a pitch that sounds: it sounds on, not begun twice) */
        if (!was)
            g_held[t]++;
        mods_key(t, n->vel, g_held[t]);                   /* the track's modulators hear it (an envelope, a note's new value) */
        ZOWN[t][p] |= (uint8_t)(ctx->own != 0), ZOUT[t][p] |= (uint8_t)(ctx->out != 0), ZFAR[t][p] |= (uint8_t)ctx->fars;
        if (gl_air[t] || g_off[t]) {                    /* (a note that glided from here may still hold the key) */
            if (was)
                gl_unkey(t, md_each_of(t, key_of(t, p)));
            key = gl_key(t, p, &ch), set_key(t, p, key);
        }
        md_each_on(t, key, ch);                         /* (its bend is there before it: 807) */
        q_deliver(t, p, key, n->vel, n->clip, n->step, slide, ctx->own, ctx->fars, ctx->out);
        return;
    }
    if (*c > 1) {                                       /* another note that came to this pitch still sounds */
        --*c;
        return;
    }
    if (*c) {
        const int own = ZOWN[t][p], out = ZOUT[t][p];
        const unsigned fars = ZFAR[t][p];
        *c = 0, ZOWN[t][p] = ZOUT[t][p] = ZFAR[t][p] = 0;
        g_held[t] -= g_held[t] > 0;
        mods_key(t, 0, g_held[t]);
        if (!ctx->quiet)
            q_deliver(t, p, key_of(t, p), 0, -1, 0, 0, own, fars, out);
        if (g_off[t])
            gl_unkey(t, md_each_of(t, key_of(t, p))), set_key(t, p, p);
    }                                                   /* (an end of a note this end never sounded, or ended already, goes nowhere: every note a track begins comes through here) */
}
/* the notes that glide (core/glide.h): one leaves its pitch, and comes to another, with its key and where it goes. An end that comes for a pitch it left goes nowhere */
int z_key(int t, int pitch) { return ZC[t][pitch & 127] ? key_of(t, pitch & 127) : -1; }
int z_taken(int t, int key, int but)
{
    int p;
    if (ZC[t][key] && key != but && !ZK[t][key])
        return 1;
    for (p = 0; p < 128 && g_off[t]; p++)
        if (p != but && ZC[t][p] && ZK[t][p] == key + 1)
            return 1;
    return 0;
}
int z_up(int t, int p, int *own, int *out)
{
    const int key = key_of(t, p &= 127);
    int s, i;
    if (!ZC[t][p] || ZFAR[t][p])
        return -1;
    for (s = 0; s < FD_NMFX; s++)                       /* (what those that only show keep of it, m_next_why lets no other be here: an end at the pitch it left is another note's) */
        for (i = 0; i < Z[t][s].npr && slot_on(&P.t[t], s); i++)
            if (Z[t][s].pr[i].in == p)
                Z[t][s].pr[i--] = Z[t][s].pr[--Z[t][s].npr];
    *own = ZOWN[t][p], *out = ZOUT[t][p];
    ZC[t][p] = ZOWN[t][p] = ZOUT[t][p] = 0, set_key(t, p, p);
    return key;
}
void z_away(int t, int p, int key, int own, int out)
{
    g_held[t] -= g_held[t] > 0;
    mods_key(t, 0, g_held[t]);
    q_deliver(t, p, key, 0, -1, 0, 0, own, 0, out);
}
/* one pair's note ends: on along where it went */
static void end_pair(fd_zout *ctx, int s, int i)
{
    zslot *z = &Z[ctx->t][s];
    fd_znote off;
    fd_zout o = *ctx;
    const int to = z->pr[i].to;
    memset(&off, 0, sizeof off);
    off.pitch = z->pr[i].out, off.clip = -1, off.from = (uint8_t)(ZF_SLOT + s), off.tick = Q.tick;
    o.jat = z->pr[i].jat, o.jto = z->pr[i].jto, o.entry = 0, o.lane = -1;
    if (--z->pr[i].n == 0)
        z->pr[i] = z->pr[--z->npr];
    pass(&o, to, &off);
}
/* the notes that one note into place s put out end (all: every time it came in, as when the same key comes again) */
static void end_in(fd_zout *ctx, int s, int in, int all)
{
    zslot *z = &Z[ctx->t][s];
    int i, again = 1;
    while (again) {
        again = 0;
        for (i = 0; i < z->npr; i++)
            if (z->pr[i].in == in) {
                const int last = z->pr[i].n == 1;
                end_pair(ctx, s, i);
                again |= all && !last;
                if (last)
                    i--;
            }
    }
}
static void x_note(fd_zout *ctx, int s, const fd_znote *n);
static void run(fd_zout *ctx, int s, const fd_znote *n)
{
    zslot *z = zs(ctx->t, s);
    const fd_devtype *y = r_type_mfx(P.t[ctx->t].mfx[s]);
    fd_zout o = *ctx;
    float v[FD_INSP];
    o.s = s, o.in = n->pitch, o.lane = -1, o.entry = 0, o.ev = ++g_ev, o.still = !n->vel && ctx->entry && ctx->still;
    if (n->vel) {
        zown *w = ZW[ctx->t][s];
        int p;
        for (p = 0; p < 128 && ctx->who.ch; p++)        /* (a note let go whose channel is this one's now: it has it no more) */
            if (w[p].up && w[p].ch == ctx->who.ch)
                w[p].ch = 0;
        z->lclip = n->clip, z->lstep = n->step, z->straight = ctx->entry, w[n->pitch & 127] = ctx->who, w[n->pitch & 127].up = 0;
    } else if (!o.still)
        ZW[ctx->t][s][n->pitch & 127].up = 1;
    if (r_miclass(P.t[ctx->t].mfx[s])) {                /* one from outside: it is told of it this stretch (z_tick) */
        x_note(ctx, s, n);
        return;
    }
    lvals(ctx->t, s, v);
    if (n->vel && ctx->entry && z->npr)
        end_in(ctx, s, n->pitch, 1);                    /* the same key again into the zone: what it put out before ends */
    g_rolling = n->vel ? z : 0;
    if (y && y->mfx && y->mfx->note)
        y->mfx->note(z->st, v, n, &o);
    g_rolling = 0;
    if (!n->vel && !o.still)
        end_in(ctx, s, n->pitch, 0);
}
/* on from place s: the next place that holds a device switched on, or the far end */
static void pass(fd_zout *ctx, int s, const fd_znote *n)
{
    const fd_track *k = &P.t[ctx->t];
    for (; s < FD_NMFX; s++)
        if (slot_on(k, s)) {
            run(ctx, s, n);
            return;
        }
    fin(ctx, n);
}
int z_track(const fd_zout *o) { return o->t; }
/* for a device that strikes again what a key still held made (CHORD, cd_tick): what that key put out at this place ends;
 * then z_as_key makes what is put out next that key's, so it ends with the key */
static void z_restrike(fd_zout *o, int key)
{
    fd_zout q = *o;
    q.in = (uint8_t)key, q.lane = -1, q.entry = 0;
    end_in(&q, o->s, key, 1);
}
static void z_as_key(fd_zout *o, int key) { o->in = (uint8_t)key, o->ev = ++g_ev, o->lane = -1, o->entry = 0; }
int z_slot(const fd_zout *o) { return o->s; }
/* where what place s puts out goes on: past a SELECT's lane, on beyond its lanes; a SELECT's choice, into its lane */
static int next_of(const fd_zout *o)
{
    if (o->lane >= 0)
        return o->s + 1 + o->lane;
    return o->s == o->jat ? o->jto : o->s + 1;
}
/* whose bend and pressure what a place puts out has: the note's that came in, where it is made of one; what a device plays by itself, the newest's of its
 * pitch that came in, or of that pitch in a lower or a higher octave (an arp's), one still held before one let go; none, where there is no such note */
static zown who_of(const fd_zout *o, int pitch)
{
    const zown *w = ZW[o->t][o->s];
    int up, p;
    if (o->of)
        return w[(o->of - 1) & 127];
    if (o->in < 128)
        return w[o->in];
#define THAT(q) ((q) >= 0 && (q) < 128 && (w[q].ch || w[q].key) && w[q].up == up)
    for (up = 0; up < 2; up++) {
        if (THAT(pitch))
            return w[pitch];
        for (p = 12; p <= 48; p += 12)
            if (THAT(pitch - p) || THAT(pitch + p))
                return w[THAT(pitch - p) ? pitch - p : pitch + p];
    }
#undef THAT
    return (zown){ 0, 0, 0 };
}
void z_put(fd_zout *o, const fd_znote *n)
{
    zslot *z = &Z[o->t][o->s];
    fd_zout go = *o;
    int i, to = next_of(o);
    if (n->pitch > 127)
        return;
    go.lane = -1, go.entry = 0, go.given = go.of = 0;
    if (n->vel && !o->given)
        go.who = who_of(o, n->pitch);
    if (o->lane >= 0) {                                 /* a SELECT's: into its lane, and from there on past all its lanes */
        go.jat = (uint8_t)to, go.jto = o->jto;
        if (!slot_on(&P.t[o->t], to))
            to = o->jto;                                /* (the lane's device is off: straight on) */
    }
    if (n->vel) {
        const uint32_t ev = o->in == ZIN_SELF ? ++g_ev : o->ev;     /* (each note a device plays by itself is one of its own) */
        for (i = 0; i < z->npr; i++)
            if (z->pr[i].in == o->in && z->pr[i].out == n->pitch) {
                if (z->pr[i].ev == ev)
                    return;                             /* that note put out this pitch already */
                if (z->pr[i].n == 255)
                    return;
                z->pr[i].n++, z->pr[i].ev = ev;         /* the same again, from another note that came in: counted */
                go.jat = z->pr[i].jat, go.jto = z->pr[i].jto, to = z->pr[i].to;
                pass(&go, to, n);
                return;
            }
        if (z->npr >= NPAIR)
            return;                                     /* no room to remember it: not played, so never left sounding */
        z->pr[z->npr].in = o->in, z->pr[z->npr].out = n->pitch, z->pr[z->npr].to = (uint8_t)to;
        z->pr[z->npr].jat = go.jat, z->pr[z->npr].jto = go.jto, z->pr[z->npr].n = 1, z->pr[z->npr].ev = ev, z->npr++;
        pass(&go, to, n);
        return;
    }
    {                                                   /* an end a device puts out: one of the notes of that pitch it put out (its own note's first) */
        int best = -1;
        for (i = 0; i < z->npr; i++)
            if (z->pr[i].out == n->pitch && (o->in == ZIN_SELF ? z->pr[i].in == ZIN_SELF : 1) && (best < 0 || z->pr[i].in == o->in))
                best = i;
        if (best >= 0)
            end_pair(&go, o->s, best);
    }
}

/* ------------------------------------------------------------------ MIDI effects from outside (device.h; docs/M0-AUDIT.md 806)
 * Each place keeps what came to it since it last ran, and which notes it was told of have not ended: it is never told
 * of a pitch twice without its end between, however many notes hold it. Its state is the device's, by its id, so one
 * that moves keeps it; it comes from the pool (pool.c), and until it has come its notes pass it.
 *
 * The bend, the pressure and the controllers of a track pass the same devices, once a stretch: what the hand changed is
 * a list, a device that asks for one of them takes it off the list, and what it puts out goes on. What is left past the
 * last place is what the track hears (mod.c, md_out). Of these only what a device put out itself goes out as MIDI. */
#define XQ 256                                          /* what may wait for a device in a stretch: past XROOM only the ends of notes */
#define XROOM 96
#define XOUT 256
#define XCC 64
typedef struct {
    uint32_t id;                                        /* the device that stands here, as the plan last saw it; 0 none from outside */
    uint8_t kind;
    void *st;                                           /* its state; 0: it has not come yet */
    int nq;
    uint8_t held[128];
    fd_midiev q[XQ];
    /* one that takes each note by itself: the channel each pitch was given, and of each channel, whose it is, what was told of it, and when it was last given */
    uint8_t cof[128];
    struct { zown who; uint8_t used, n, press; int bend; uint32_t at; } c[16];
    uint32_t cat;
} xplace;
static xplace XP[FD_NT][FD_NMFX];
static struct { uint32_t id; uint8_t kind; void *st; } XS[FD_NT * FD_NMFX];    /* the devices that have state: id 0 is a free row */
typedef struct { uint8_t st, d1, d2, own; } xctl;       /* own: a device put it out itself */
static struct {
    uint8_t on;                                         /* a device from outside is at work here */
    int hand[4];                                        /* bend, pressure, controllers 1 and 11 as its devices were last told the hand has them */
    int now[4];                                         /* .. and as the track hears them */
    int want[2], sent[2];                               /* the bend and the pressure out as MIDI, each from its rest: as the devices have them, and as they were last sent */
    uint8_t ch;                                         /* .. on this channel */
    uint8_t cc[XCC][2];                                 /* the other controllers that came since */
    int ncc;
    uint8_t ccv[128], ccw[128];                         /* controllers on their way out as MIDI: the newest of each, and which wait */
} XT[FD_NT];
static const int XREST[4] = { 8192, 0, 0, 0 };
static int g_xwait, g_xbake, g_xplayed;                 /* one waits for memory; the track being baked, and 1; the clock ran at the last stretch */
static int64_t g_xfrom;                                 /* .. from this tick */
static uint8_t g_xgo;                                   /* this stretch: 1 the clock began, 2 it stopped */
void (*z_drop_hook)(const struct fd_miclass *c, void *state);     /* 0, or: told of a state about to be let go, as x_drop_hook */

static void each_put(int t, int ch, int bend, int press)      /* a place's bend and pressure from now */
{
    if (EV[t][ch].bend == bend && EV[t][ch].press == press)
        return;
    EV[t][ch].bend = bend, EV[t][ch].press = (uint8_t)press;
    md_each(t, ch, (float)bend * (EACH_SEMIS / (bend > 0 ? 8191.0f : 8192.0f)), (float)press / 127.0f);
}
void z_seq_put(int t, unsigned which, const float semis[], const float press[])       /* .. the sequencer's: exactly to who plays them here, and as near as MIDI says it out there */
{
    int i;
    md_each_seq(t, which, semis, press);
    for (i = 0; i < FD_NSEQCH; i++)
        if (which >> i & 1) {
            const float b = semis[i] * (semis[i] > 0 ? 8191.0f / EACH_SEMIS : 8192.0f / EACH_SEMIS);
            EV[t][FD_SEQCH + i].bend = (int)(b < 0 ? b - 0.5f : b + 0.5f), EV[t][FD_SEQCH + i].press = (uint8_t)(press[i] * 127 + 0.5f);
        }
}
void z_seq_rest(int t, int ch) { EV[t][ch].bend = 0, EV[t][ch].press = 0; }
int z_each_at(int t, int ch, int *bend, int *press)
{
    if (t < 0 || t >= FD_NT || ch < 1 || ch >= FD_NEACH)
        return 0;
    *bend = EV[t][ch].bend + 8192, *press = EV[t][ch].press;
    return 1;
}
int z_each(int t)
{
    const fd_track *k = &P.t[t & (FD_NT - 1)];
    int s, any = 0;
    for (s = 0; s < FD_NMFX && k->type != TY_AUDIO && !any; s++) {
        const fd_miclass *c = slot_on(k, s) ? r_miclass(k->mfx[s]) : 0;
        any = c && (c->takes & FD_TAKE_EACH);
    }
    return any;
}
void z_key_press(int t, int pitch, int v) { if (t >= 0 && t < FD_NT) KP[t][pitch & 127] = (uint8_t)(v < 0 ? 0 : v > 127 ? 127 : v); }
static float top_of(int t, int from)                    /* .. of the notes at the places from there on */
{
    int p, top = 0;
    for (p = 0; p < 128; p++) {
        const int ch = ZC[t][p] ? md_each_of(t, key_of(t, p)) : -1;
        if (ch >= from && EV[t][ch].press > top)
            top = EV[t][ch].press;
    }
    return fmaxf((float)top / 127.0f, gl_top(t));
}
float z_each_top(int t) { return top_of(t, 0); }
float z_shape_top(int t) { return top_of(t, FD_SEQCH); }
static void x_free(int kind, void *st)
{
    if (z_drop_hook)
        z_drop_hook(r_miclass(kind), st);
    d_trash(st);
}
/* the device from outside at a place that can be run: the one the project has there, with its state; 0 none */
static xplace *x_at(int t, int s)
{
    xplace *x = &XP[t][s];
    return x->st && x->id == P.t[t].id_mfx[s] && x->kind == P.t[t].mfx[s] ? x : 0;
}
static void x_quiet(int t, int s)                       /* nothing is held there, and its notes' channels are at rest */
{
    xplace *x = &XP[t][s];
    int c;
    memset(x->held, 0, sizeof x->held), memset(x->cof, 0, sizeof x->cof), memset(x->c, 0, sizeof x->c), memset(ZW[t][s], 0, sizeof ZW[t][s]);
    for (c = 1; c < 16; c++)
        each_put(t, 16 * s + c, 0, 0);
}
static void x_end_own(int t, int s)                     /* every note it has sounding ends, wherever it went on to */
{
    fd_zout o;
    memset(&o, 0, sizeof o);
    o.t = t, o.s = s, o.in = ZIN_SELF, o.lane = -1, o.jat = 255;
    while (Z[t][s].npr)
        end_pair(&o, s, Z[t][s].npr - 1);
}
int z_plan(void)
{
    int t, s, i, moved = 0;
    g_xwait = 0;
    for (t = 0; t < FD_NT; t++)
        for (s = 0; s < FD_NMFX; s++) {
            const fd_track *k = &P.t[t];
            xplace *x = &XP[t][s];
            const int has = k->type != TY_AUDIO && k->id_mfx[s] && r_miclass(k->mfx[s]);
            const uint32_t id = has ? k->id_mfx[s] : 0;
            const uint8_t kind = has ? k->mfx[s] : 0;
            if (x->id == id && x->kind == kind)
                continue;
            if (x->id)
                x_end_own(t, s);                        /* (whoever changed the zone has hushed it already: nothing is left on if they did not) */
            x->id = id, x->kind = kind, x->st = 0, x->nq = 0, moved = 1;
            x_quiet(t, s);
        }
    for (i = 0; i < FD_NT * FD_NMFX && moved; i++) {    /* one that is nowhere in the project any more gives its state back */
        int used = 0;
        for (t = 0; t < FD_NT && XS[i].id; t++)
            for (s = 0; s < FD_NMFX; s++)
                used |= XP[t][s].id == XS[i].id && XP[t][s].kind == XS[i].kind;
        if (XS[i].id && !used)
            x_free(XS[i].kind, XS[i].st), XS[i].id = 0, XS[i].st = 0;
    }
    for (t = 0; t < FD_NT; t++)
        for (s = 0; s < FD_NMFX; s++) {
            xplace *x = &XP[t][s];
            int row = -1;
            if (!x->id || x->st)
                continue;
            for (i = 0; i < FD_NT * FD_NMFX && !x->st; i++)
                if (XS[i].id == x->id && XS[i].kind == x->kind)
                    x->st = XS[i].st;                   /* it only moved */
                else if (!XS[i].id && row < 0)
                    row = i;
            if (!x->st && row >= 0 && (x->st = pool_take(pool_of(r_miclass(x->kind)->state_size))))
                XS[row].id = x->id, XS[row].kind = x->kind, XS[row].st = x->st;
            g_xwait |= !x->st;
        }
    return g_xwait;
}
int z_waiting(void) { return g_xwait; }
int z_states(void)
{
    int i, n = 0;
    for (i = 0; i < FD_NT * FD_NMFX; i++)
        n += XS[i].id != 0;
    return n;
}
static void x_forget(void)                              /* another project: none of its devices is one of the last one's */
{
    int i;
    for (i = 0; i < FD_NT * FD_NMFX; i++)
        if (XS[i].id)
            x_free(XS[i].kind, XS[i].st);
    memset(XS, 0, sizeof XS), memset(XP, 0, sizeof XP);
}
static void x_reset(int kind, void *st)
{
    const fd_miclass *c = r_miclass(kind);
    if (c->reset)
        c->reset(st);
    else
        memset(st, 0, c->state_size);
}

/* where a note came from, as a device is told it, and back: a step, a hand, another track (its notes are played here and go no further, with a device or without) */
enum { TAG_AWAY = -1, TAG_HAND = -2 };
static int32_t tag_of(const fd_zout *o, const fd_znote *n)
{
    return o->away == AW_FAR ? TAG_AWAY : o->away == AW_MADE ? 0 : n->clip < 0 || n->clip >= FD_NCA || n->step < 0 || n->step >= FD_NS ? TAG_HAND : 1 + n->clip * FD_NS + n->step;
}
static void tag_to(int32_t tag, fd_znote *n)
{
    const int ok = tag > 0 && tag <= FD_NCA * FD_NS;
    n->clip = (int8_t)(ok ? (tag - 1) / FD_NS : -1), n->step = (int16_t)(ok ? (tag - 1) % FD_NS : 0);
}
/* the tracks among `fars` that a note a device made itself may go to: not one whose own devices would send it round to t again, for ever */
static int plays_on(int t)                              /* some device of its own plays notes by itself, which go where the track's go */
{
    int s;
    for (s = 0; s < FD_NMFX && P.t[t].type != TY_AUDIO; s++)
        if (slot_on(&P.t[t], s) && (x_at(t, s) || (r_type_mfx(P.t[t].mfx[s])->mfx && r_type_mfx(P.t[t].mfx[s])->mfx->tick)))
            return 1;
    return 0;
}
static unsigned not_round(int t, unsigned fars)
{
    int u, w;
    for (u = 0; u < FD_NT; u++)
        if (fars >> u & 1) {
            unsigned to = 1u << u, was = 0, done = 0;
            while (to != was)
                for (was = to, w = 0; w < FD_NT; w++)
                    if ((to & ~done) >> w & 1) {
                        done |= 1u << w;
                        if (w != t && plays_on(w))
                            to |= P.t[w].evs;
                    }
            if (to >> t & 1)
                fars &= ~(1u << u);
        }
    return fars;
}
static int x_push(xplace *x, int st, int d1, int d2, int slide, int32_t tag)
{
    fd_midiev *e = &x->q[x->nq];
    if (x->nq >= ((st & 0xF0) == 0x80 ? XQ : XROOM)) {
        Q.dropped++;
        return 0;
    }
    e->st = (uint8_t)st, e->d1 = (uint8_t)d1, e->d2 = (uint8_t)d2, e->slide = (uint8_t)(slide != 0), e->tag = tag, x->nq++;
    return 1;
}
/* what a channel's note has now that its device was not told */
static int each_new(int t, const xplace *x, int c, fd_midiev *e)
{
    const zown w = x->c[c].who;
    const int b = w.ch ? EV[t][w.ch].bend : 0, own = w.ch ? EV[t][w.ch].press : 0, key = w.key ? KP[t][w.key - 1] : 0, p = own > key ? own : key;
    int n = 0;
    memset(e, 0, 2 * sizeof *e);
    if (b != x->c[c].bend)
        e[n].st = (uint8_t)(0xE0 | c), e[n].d1 = (uint8_t)((b + 8192) & 127), e[n].d2 = (uint8_t)((b + 8192) >> 7), n++;
    if (p != x->c[c].press)
        e[n].st = (uint8_t)(0xD0 | c), e[n].d1 = (uint8_t)p, n++;
    return n;
}
static void each_told(xplace *x, const fd_midiev *e)
{
    if ((e->st & 0xF0) == 0xE0)
        x->c[e->st & 15].bend = (e->d2 << 7 | e->d1) - 8192;
    else
        x->c[e->st & 15].press = e->d1;
}
/* a channel for a note that comes: one no note is on, the one longest unused; with none free, the one given longest ago is shared. Told of it first: its bend and pressure */
static int each_chan(int t, xplace *x, int p, zown who)
{
    fd_midiev e[2];
    int c, best = 0, i, n;
    for (c = 1; c < 16; c++)
        if (!best || (x->c[c].n == 0) > (x->c[best].n == 0) || ((x->c[c].n == 0) == (x->c[best].n == 0) && x->c[c].at < x->c[best].at))
            best = c;
    x->c[best].who = who, x->c[best].used = 1, x->c[best].at = ++x->cat, x->cof[p] = (uint8_t)best;
    n = each_new(t, x, best, e);
    for (i = 0; i < n; i++)
        if (x_push(x, e[i].st, e[i].d1, e[i].d2, 0, 0))
            each_told(x, &e[i]);
    return best;
}
/* the note on its channel has ended: the channel is free, no key presses it any more, and it is told of its bend until another has it. One that shared it goes on, with its own */
static void each_let(int t, int s, xplace *x, int p)
{
    const int c = x->cof[p];
    int q;
    x->c[c].n -= x->c[c].n > 0, x->c[c].at = ++x->cat;
    if (!x->c[c].n)
        x->c[c].who.key = 0;
    for (q = 0; q < 128 && x->c[c].n; q++)
        if (q != p && x->held[q] && x->cof[q] == c)
            x->c[c].who = ZW[t][s][q];
}
/* a note comes to a device from outside, or ends */
static void x_note(fd_zout *ctx, int s, const fd_znote *n)
{
    xplace *x = x_at(ctx->t, s);
    const int p = n->pitch & 127, each = x && r_miclass(x->kind)->takes & FD_TAKE_EACH;
    fd_zout o = *ctx;
    if (!n->vel) {
        if (!x || !x->held[p])
            end_in(ctx, s, p, 0);                       /* (one that passed it before its state came) */
        else if (--x->held[p] == 0) {
            x_push(x, 0x80 | x->cof[p], p, 0, 0, 0);
            if (each)
                each_let(ctx->t, s, x, p);
        }
        return;
    }
    if (!x) {
        o.s = s, o.in = (uint8_t)p, o.lane = -1, o.entry = 0, o.ev = ++g_ev;
        if (ctx->entry)
            end_in(ctx, s, p, 1);
        z_put(&o, n);
        return;
    }
    if (x->held[p] && !n->slide && x->nq + 2 > XROOM) { /* no room for its beginning, so none for the end before it: that note sounds on until both keys have let go */
        Q.dropped++, x->held[p] += x->held[p] < 255;
        return;
    }
    if (x->held[p] && !n->slide) {                      /* the same pitch again: the one before ends first, as at the far end (fin) */
        x_push(x, 0x80 | x->cof[p], p, 0, 0, 0);
        if (each)
            each_let(ctx->t, s, x, p);
    }
    if (x->held[p] && n->slide)
        x->held[p] += x->held[p] < 255;
    else {
        const int c = each ? each_chan(ctx->t, x, p, ctx->who) : 0;
        if (x_push(x, 0x90 | c, p, n->vel, n->slide, tag_of(ctx, n)))
            x->held[p] += x->held[p] < 255, x->c[c].n += c && x->c[c].n < 255;
    }
}
int z_cc(int t, int num, int val)
{
    int s;
    if (num >= 120)
        return 0;                                       /* (all sound off and the like: not a controller) */
    for (s = 0; s < FD_NMFX; s++)
        if (slot_on(&P.t[t], s) && x_at(t, s) && r_miclass(P.t[t].mfx[s])->takes & FD_TAKE_CC) {
            const int i = XT[t].ncc < XCC ? XT[t].ncc++ : XCC - 1;
            XT[t].cc[i][0] = (uint8_t)num, XT[t].cc[i][1] = (uint8_t)val;
            return 1;
        }
    return 0;
}

/* a bend's place, 0..1 with a half at rest, as MIDI has it (0..16383, 8192 at rest: seq.c, q_midi_in) and back */
static int bend14(float v) { return v > 0.5f ? 8192 + (int)lroundf((v - 0.5f) * 16382.0f) : (int)lroundf(v * 16384.0f); }
static float bend01(int b) { return b > 8192 ? 0.5f + (float)(b - 8192) / 16382.0f : (float)b / 16384.0f; }
static int which(const xctl *e) { return e->st == 0xE0 ? 0 : e->st == 0xD0 ? 1 : e->d1 == 1 ? 2 : e->d1 == 11 ? 3 : -1; }
static uint32_t takes_of(const xctl *e) { return e->st == 0xE0 ? FD_TAKE_BEND : e->st == 0xD0 ? FD_TAKE_PRESS : FD_TAKE_CC; }
static int worth(const xctl *e) { return e->st == 0xE0 ? e->d2 << 7 | e->d1 : e->st == 0xD0 ? e->d1 : e->d2; }
static void x_say(int t) { md_out(t, XT[t].on, bend01(XT[t].now[0]), (float)XT[t].now[2] / 127.0f, (float)XT[t].now[1] / 127.0f, (float)XT[t].now[3] / 127.0f); }
static void x_tell(int t, int out, int must)            /* what of the bend and the pressure out there is not as it should be: at rest, if its notes do not go out */
{
    const int b = 8192 + (out ? XT[t].want[0] : 0), p = out ? XT[t].want[1] : 0;
    if (XT[t].ch != P.t[t].mo) {                        /* its notes go out on another channel now: what is bent on the last one goes to rest there first */
        if (XT[t].sent[0] && q_ctl_at(t, XT[t].ch, 0xE0, 0, 64, must))
            XT[t].sent[0] = 0;
        if (XT[t].sent[1] && q_ctl_at(t, XT[t].ch, 0xD0, 0, 0, must))
            XT[t].sent[1] = 0;
        if (XT[t].sent[0] || XT[t].sent[1])
            return;
        XT[t].ch = P.t[t].mo;
    }
    if (b - 8192 != XT[t].sent[0] && q_ctl_out(t, 0xE0, b & 127, b >> 7, must))
        XT[t].sent[0] = b - 8192;
    if (p != XT[t].sent[1] && q_ctl_out(t, 0xD0, p, 0, must))
        XT[t].sent[1] = p;
}
int z_ctl_sent(int t) { return XT[t].sent[0] || XT[t].sent[1]; }
/* the track falls silent, or has no such device any more: its bend and pressure are let go, here and out there, and its
 * devices are told afresh where the hand is */
static void x_rest(int t)
{
    if (!XT[t].on)
        return;
    memcpy(XT[t].hand, XREST, sizeof XREST), memcpy(XT[t].now, XREST, sizeof XREST);
    XT[t].want[0] = XT[t].want[1] = 0, XT[t].ncc = 0;
    memset(XT[t].ccw, 0, sizeof XT[t].ccw);
    x_tell(t, 1, 1);                                    /* (no room for it now: said again each stretch until there is, z_tick_one) */
    x_say(t);
}
/* what the hand changed on the track since the last stretch */
static int x_hand(int t, xctl *l)
{
    const int v[4] = { bend14(md_hand(t, XS_BEND)), (int)lroundf(md_hand(t, XS_PRESS) * 127), (int)lroundf(md_hand(t, XS_WHEEL) * 127), (int)lroundf(md_hand11(t) * 127) };
    int i, n = 0;
    if (!XT[t].on) {
        XT[t].on = 1;
        x_rest(t);
    }
    for (i = 0; i < 4; i++)
        if (v[i] != XT[t].hand[i]) {
            l[n].st = i == 0 ? 0xE0 : i == 1 ? 0xD0 : 0xB0, l[n].own = 0;
            l[n].d1 = (uint8_t)(i == 0 ? v[i] & 127 : i == 1 ? v[i] : i == 2 ? 1 : 11), l[n].d2 = (uint8_t)(i == 0 ? v[i] >> 7 : i == 1 ? 0 : v[i]);
            XT[t].hand[i] = v[i], n++;
        }
    for (i = 0; i < XT[t].ncc; i++)
        l[n].st = 0xB0, l[n].d1 = XT[t].cc[i][0], l[n].d2 = XT[t].cc[i][1], l[n].own = 0, n++;
    XT[t].ncc = 0;
    return n;
}
/* what of it all came past the last place: heard here, and out as MIDI where a device put it out */
static void x_far(int t, const xctl *l, int n, int out)
{
    int i, w;
    for (i = 0; i < n; i++) {
        w = which(&l[i]);
        if (w >= 0)
            XT[t].now[w] = worth(&l[i]);
        if (l[i].own && w >= 0 && w < 2)
            XT[t].want[w] = worth(&l[i]) - XREST[w];
        else if (l[i].own && P.t[t].mo)
            XT[t].ccv[l[i].d1] = l[i].d2, XT[t].ccw[l[i].d1] = 1;
    }
    x_say(t);
    x_tell(t, out, 0);
    if (!out)
        return;                                         /* (muted, or its notes do not go out: it is sent when they do) */
    for (i = 0; i < 120; i++)
        if (XT[t].ccw[i] && q_ctl_out(t, 0xB0, i, XT[t].ccv[i], 0))
            XT[t].ccw[i] = 0;
}
#define XLIST 512
/* one stretch of the device at place o->s: what came to it, its answer on its way. Returns how long the track's list is now */
static int x_run(xplace *x, const float *v, int64_t from, int64_t to, int frames, fd_zout *o, xctl *l, int n)
{
    static fd_midiev in[8 + XLIST + XQ + 30], out[XOUT];
    const fd_miclass *c = r_miclass(x->kind);
    const int bake = g_xbake != 0, turn = bake ? (from == 0) : g_xgo, playing = bake || Q.playing;
    const int64_t at = from - (bake ? 0 : q_grid0());
    const int each = (c->takes & FD_TAKE_EACH) != 0;
    unsigned made = 0;
    int asked = 0;
    fd_mictx ctx;
    fd_zout go;
    int i, m = 0, kept = 0;
    memset(in, 0, 8 * sizeof in[0]);
    if (c->takes & FD_TAKE_CLOCK) {
        int64_t k = (at + 191) / 192;
        if (turn)
            in[m++].st = turn == 1 ? 0xFA : 0xFC;
        for (; playing && k * 192 < at + (to - from) && m < 8; k++)
            in[m++].st = 0xF8;
    }
    for (i = 0; i < n; i++)
        if (c->takes & takes_of(&l[i]))
            in[m].st = l[i].st, in[m].d1 = l[i].d1, in[m].d2 = l[i].d2, in[m].slide = 0, in[m].tag = 0, m++;
        else
            l[kept++] = l[i];
    n = kept;
    memcpy(in + m, x->q, sizeof x->q[0] * (size_t)x->nq), m += x->nq, x->nq = 0;
    for (i = 1; i < 16 && each; i++)                    /* what the hand, or a device before it, does to the notes it has */
        if (x->c[i].used) {
            const int k = each_new(o->t, x, i, in + m);
            int j;
            for (j = 0; j < k; j++)
                each_told(x, &in[m++]);
        }
    memset(&ctx, 0, sizeof ctx);
    ctx.rate = FD_SR, ctx.bpm = P.bpm, ctx.beats = bake ? (double)from / (FD_STEP * 4.0) : q_beats(), ctx.v = v, ctx.n = frames, ctx.playing = playing;
    m = c->run(x->st, &ctx, in, m, out, XOUT);
    m = m < 0 ? 0 : m > XOUT ? XOUT : m;
    for (i = 0; i < m; i++) {
        const int st = out[i].st >= 0xF0 ? 0 : out[i].st & 0xF0, d1 = out[i].d1 & 127, d2 = out[i].d2 & 127, ch = each && out[i].st < 0xF0 ? out[i].st & 15 : 0;
        if (ch && (st == 0xE0 || st == 0xD0)) {         /* a note's own: heard from now by every note on that channel of its */
            const int k = 16 * o->s + ch;
            each_put(o->t, k, st == 0xE0 ? (d2 << 7 | d1) - 8192 : EV[o->t][k].bend, st == 0xD0 ? d1 : EV[o->t][k].press);
            continue;
        }
        if (st == 0x90 || st == 0x80) {
            fd_znote e;
            memset(&e, 0, sizeof e);
            e.tick = Q.tick, e.pitch = (uint8_t)d1, e.vel = (uint8_t)(st == 0x90 ? d2 : 0), e.slide = (uint8_t)(e.vel && out[i].slide), e.from = (uint8_t)(ZF_SLOT + o->s);
            tag_to(e.vel ? out[i].tag : 0, &e);
            go = *o;
            if (out[i].tag == TAG_AWAY)                 /* another track's note, or one made from it */
                go.away = AW_FAR, go.fars = 0, go.out = 0;
            else if (out[i].tag <= 0 && out[i].tag != TAG_HAND) {     /* it does not say where it came from */
                if (!asked)
                    made = not_round(o->t, o->fars), asked = 1;
                go.away = AW_MADE, go.fars = made;
            }
            if (each)
                go.given = 1, go.who.ch = (uint8_t)(ch ? 16 * o->s + ch : 0), go.who.key = 0;
            z_put(&go, &e);
        } else if ((st == 0xE0 || st == 0xD0 || (st == 0xB0 && d1 < 120)) && n < XLIST)
            l[n].st = (uint8_t)st, l[n].d1 = (uint8_t)d1, l[n].d2 = (uint8_t)(st == 0xD0 ? 0 : d2), l[n].own = 1, n++;
    }
    return n;
}
/* Track t's play runs on states of their own while it is baked (seq.c, q_bake_fx): what a device had learned as it
 * played is as it was after. One whose memory is not ready runs on its own state, begun again */
void z_bake(int t, int on)
{
    static void *was[FD_NMFX];
    static uint8_t lent[FD_NMFX];
    int s;
    if (on)
        z_plan();
    for (s = 0; s < FD_NMFX; s++) {
        xplace *x = &XP[t][s];
        if (on) {
            void *st = x->id ? pool_take(pool_of(r_miclass(x->kind)->state_size)) : 0;
            was[s] = x->st, lent[s] = st != 0;
            if (st)
                x->st = st;
        } else if (lent[s])
            x_free(x->kind, x->st), x->st = was[s], lent[s] = 0;
    }
    g_xbake = on ? t + 1 : 0;
}

static void rk_forget(void *st, const float *v);
static fd_zout entry_ctx(int t, int own, unsigned fars, int out)
{
    fd_zout ctx;
    memset(&ctx, 0, sizeof ctx);
    ctx.t = t, ctx.own = own, ctx.fars = fars, ctx.out = out, ctx.lane = -1, ctx.jat = 255, ctx.entry = 1;
    return ctx;
}
static void begin(int t, int pitch, int vel, int clip, int step, int slide, int from, int own, unsigned fars, int out, int ch)
{
    fd_zout ctx = entry_ctx(t, own, fars, out);
    fd_znote n;
    memset(&n, 0, sizeof n);
    n.tick = Q.tick, n.pitch = (uint8_t)(pitch & 127), n.vel = (uint8_t)(vel < 1 ? 1 : vel > 127 ? 127 : vel), n.clip = (int8_t)clip, n.step = (int16_t)step;
    n.slide = (uint8_t)slide, n.from = (uint8_t)from, ctx.away = from >= ZF_TRACK && from < ZF_SLOT ? AW_FAR : AW_OWN;
    ctx.who.ch = (uint8_t)ch;                           /* (the place its shape has for it: 809) */
    if (from == ZF_PAD || from == ZF_MIDI)              /* (a hand's: its key's pressure is its own, and begins at nothing) */
        ctx.who.key = (uint8_t)(n.pitch + 1), KP[t][n.pitch] = 0;
    if (from != ZF_CLIP)
        ZH[t][n.pitch] |= held_by(from);
    if (P.t[t].type == TY_AUDIO)
        fin(&ctx, &n);
    else
        pass(&ctx, 0, &n);
}
void z_on(int t, int pitch, int vel, int clip, int step, int slide, int from, int own, unsigned fars, int out) { begin(t, pitch, vel, clip, step, slide, from, own, fars, out, 0); }
void z_on_at(int t, int pitch, int vel, int clip, int step, int slide, int own, unsigned fars, int out, int ch) { begin(t, pitch, vel, clip, step, slide, ZF_CLIP, own, fars, out, ch); }
void z_left(int t, int p)
{
    fd_zout o = entry_ctx(t, 1, 0, 1);
    fd_znote n;
    int s;
    memset(&n, 0, sizeof n);
    n.tick = Q.tick, n.pitch = (uint8_t)(p & 127), n.clip = -1;
    for (s = 0; s < FD_NMFX; s++)
        if (slot_on(&P.t[t], s) && m_mfx_shows(P.t[t].mfx[s])) {
            float v[FD_INSP];
            lvals(t, s, v), r_type_mfx(P.t[t].mfx[s])->mfx->note(zs(t, s)->st, v, &n, &o);
        }
}
void z_down(int t, const gl_note *g, int key, int own, int out, int vel)
{
    fd_zout ctx = entry_ctx(t, own, 0, out);
    fd_znote n;
    memset(&n, 0, sizeof n);
    n.tick = Q.tick, n.pitch = (uint8_t)(g->pitch & 127), n.vel = (uint8_t)(vel < 1 ? 1 : vel), n.clip = g->clip, n.step = g->step, n.from = ZF_CLIP;
    ctx.land = (uint8_t)(key + 1);
    pass(&ctx, 0, &n);
    if (!ZC[t][n.pitch])                                /* (no room to remember it on the way: it ends) */
        z_away(t, n.pitch, key, own, out);
}
static void z_end(int t, int pitch, unsigned fars, int quiet, int away, int hand)
{
    fd_zout ctx = entry_ctx(t, 1, fars, 1);
    fd_znote n;
    memset(&n, 0, sizeof n);
    ctx.quiet = (uint8_t)quiet, ctx.away = (uint8_t)away, ctx.still = ZH[t][pitch & 127] != 0, ctx.hand = (uint8_t)hand;
    n.tick = Q.tick, n.pitch = (uint8_t)(pitch & 127), n.clip = -1;
    if (P.t[t].type == TY_AUDIO)
        fin(&ctx, &n);
    else
        pass(&ctx, 0, &n);
}
void z_off(int t, int pitch, unsigned fars) { z_end(t, pitch, fars, 0, AW_OWN, 0); }
int z_midi_down(int t, int pitch) { return ZH[t][pitch & 127] >> (FD_NT + 1) & 1; }
void z_off_hand(int t, int pitch, int from, unsigned fars) { ZH[t][pitch & 127] &= (uint16_t)~held_by(from), z_end(t, pitch, fars, 0, AW_OWN, 1); }
void z_off_far(int t, int pitch, int from) { ZH[t][pitch & 127] &= (uint16_t)~held_by(ZF_TRACK + from), z_end(t, pitch, 0, 0, AW_FAR, 1); }       /* (a device may strike notes again at a key's end: they are the other track's as well) */
/* a note slid away from (seq.c), ended after the slide's new note has begun: a synth's voice has bent to the new pitch
 * already, so only what did not slide hears this end (a sampler's voice, the tracks its notes go to, MIDI out) */
void z_slid(int t, int pitch, unsigned fars) { z_end(t, pitch, fars, 0, AW_OWN, 0); }
void z_hush(int t)
{
    const fd_track *k = &P.t[t &= FD_NT - 1];
    int p, s, behind = 0;
    gl_rest(t);                                         /* (what glides ends: 809) */
    for (p = 0; p < 128; p++)
        if (ZC[t][p]) {
            const int own = ZOWN[t][p], out = ZOUT[t][p], key = key_of(t, p);
            const unsigned fars = ZFAR[t][p];
            ZC[t][p] = 0, ZOWN[t][p] = ZOUT[t][p] = ZFAR[t][p] = 0, set_key(t, p, p);
            q_deliver(t, p, key, 0, -1, 0, 0, own, fars, out);
        }
    g_held[t] = 0, memset(ZH[t], 0, sizeof ZH[t]);
    mods_hush(t);
    for (s = 0; s < FD_NMFX; s++) {
        zslot *z = zs(t, s);
        const fd_devtype *y = k->mfx[s] ? r_type_mfx(k->mfx[s]) : 0;
        z->npr = 0, z->lclip = -1;
        if (y && y->mfx && y->mfx->reset)
            y->mfx->reset(z->st);
        if (k->mfx[s] == MZ_RAKE && (behind || !z->straight || !slot_on(k, s)))        /* (one that keeps its keys, where their ends come no more: an effect before it, now or as they were struck, has forgotten them, or it is off) */
            rk_forget(z->st, k->mfxp[s]);
        behind |= slot_on(k, s);
        XP[t][s].nq = 0, x_quiet(t, s);
        if (XP[t][s].st)                                /* (the one that was here until now, when another has just taken its place) */
            x_reset(XP[t][s].kind, XP[t][s].st);
    }
    md_each_rest(t);
    if (!g_xbake)
        x_rest(t);
}
void z_reset(void)
{
    int t;
    x_forget();
    memset(g_held, 0, sizeof g_held);
    gl_init(), memset(ZK, 0, sizeof ZK), memset(g_off, 0, sizeof g_off);
    memset(Z, 0, sizeof Z), memset(ZC, 0, sizeof ZC), memset(ZOWN, 0, sizeof ZOWN), memset(ZOUT, 0, sizeof ZOUT), memset(ZFAR, 0, sizeof ZFAR);
    for (t = 0; t < FD_NT; t++)
        z_hush(t), q_mpe_new(t);
}

/* Each stretch of the clock, every device switched on that plays by itself (an arp, a repeat, a note held back) is
 * given it, in the zone's order; what it plays goes on from its place as any note it puts out. The clock runs when
 * the transport is stopped too, at the project's tempo, so the pads still play an arp (1.1) */
void z_tick(int64_t from, int64_t to, int n)
{
    int t;
    const int64_t at = q_grid0();
    z_plan();
    g_xgo = (uint8_t)(Q.playing ? !g_xplayed || at != g_xfrom : g_xplayed ? 2 : 0);
    g_xplayed = Q.playing, g_xfrom = at;
    for (t = 0; t < FD_NT; t++)
        z_tick_one(t, from, to, n);
}
void z_tick_one(int t, int64_t from, int64_t to, int frames)
{
    int s;
    {
        static xctl l[XLIST];
        const fd_track *k = &P.t[t];
        fd_zout o;
        int n = 0, ext = 0;
        for (s = 0; s < FD_NMFX && k->type != TY_AUDIO; s++)
            ext |= slot_on(k, s) && x_at(t, s);
        if (!g_xbake && XT[t].on && !ext) {             /* the last device from outside is gone, or off */
            x_rest(t);
            XT[t].on = 0, x_say(t);
        }
        if (!XT[t].on && (XT[t].sent[0] || XT[t].sent[1]))
            x_tell(t, 0, 1);
        if (!z_active(t))
            return;
        if (ext && !g_xbake)
            n = x_hand(t, l);
        memset(&o, 0, sizeof o);
        o.t = t, o.in = ZIN_SELF, o.lane = -1, o.jat = 255;
        q_route(t, &o.own, &o.fars, &o.out);
        for (s = 0; s < FD_NMFX; s++)
            if (slot_on(k, s)) {
                const fd_devtype *y = r_type_mfx(k->mfx[s]);
                xplace *x = x_at(t, s);
                if (x || (y && y->mfx && y->mfx->tick)) {
                    float v[FD_INSP];
                    const int je = lane_end(k, s);
                    zslot *z = zs(t, s);
                    lvals(t, s, v);
                    o.s = s, o.of = 0, o.jat = (uint8_t)(je == 255 ? 255 : s), o.jto = (uint8_t)(je == 255 ? 0 : je);
                    if (x)
                        n = x_run(x, v, from, to, frames, &o, l, n);
                    else
                        y->mfx->tick(z->st, v, from, to, &o);
                }
            }
        if (ext && !g_xbake)
            x_far(t, l, n, o.out);
    }
}
int z_view(int t, int s, uint8_t *out)
{
    const fd_devtype *y;
    memset(out, 0, FD_ZVIEW);
    if (t < 0 || t >= FD_NT || s < 0 || s >= FD_NMFX || P.t[t].mfx[s] == MZ_NONE)
        return 0;
    y = r_type_mfx(P.t[t].mfx[s]);
    out[48] = zs(t, s)->rres, out[49] = zs(t, s)->rcount;
    return y && y->mfx && y->mfx->view ? y->mfx->view(zs(t, s)->st, out) : 0;
}
static const int16_t *blob_of(const fd_zout *o) __attribute__((unused));
static const int16_t *blob_of(const fd_zout *o) { return P.t[o->t].mblob[o->s]; }

/* ------------------------------------------------------------------ the devices */
/* MONITOR (2.6): shows what passes, and changes nothing. A log of the last FD_ZMONEV events and the pitches sounding */
typedef struct { int64_t t0; int32_t tick, len; uint32_t ms; uint8_t pitch, vel, from; } mon_ev;
typedef struct { mon_ev e[FD_ZMONEV]; int head, n; uint8_t snd[16]; } mon_st;
_Static_assert(sizeof(mon_st) <= FD_ZST, "a MONITOR's log fits its room");
static void mon_note(void *st, const float *v, const fd_znote *in, fd_zout *out)
{
    mon_st *m = st;
    const int hold = v[1] >= 0.5f, all = v[0] >= 0.5f;
    if (in->vel) m->snd[in->pitch >> 3] |= (uint8_t)(1u << (in->pitch & 7));
    else if (!out->still) m->snd[in->pitch >> 3] &= (uint8_t)~(1u << (in->pitch & 7));
    if (!in->vel) {                                     /* the note's end: its length, on its row */
        int i;
        for (i = 0; i < m->n; i++) {
            mon_ev *e = &m->e[(m->head - 1 - i + 2 * FD_ZMONEV) % FD_ZMONEV];
            if (e->vel && e->pitch == in->pitch && e->len < 0) {
                const int64_t d = Q.tick - e->t0;
                e->len = (int32_t)(d > 0x7fffffff ? 0x7fffffff : d);
                break;
            }
        }
    }
    if (!hold && (in->vel || all)) {
        mon_ev *e = &m->e[m->head];
        const int64_t s = q_song_tick();
        e->t0 = Q.tick, e->tick = (int32_t)(s < 0 ? -1 : s > 0x7fffffff ? 0x7fffffff : s), e->len = in->vel ? -1 : 0;
        e->ms = q_ms(), e->pitch = in->pitch, e->vel = in->vel, e->from = in->from;
        m->head = (m->head + 1) % FD_ZMONEV;
        if (m->n < FD_ZMONEV)
            m->n++;
    }
    if (in->vel)
        z_put(out, in);
}
static void mon_reset(void *st) { memset(((mon_st *)st)->snd, 0, 16); }
int z_monitor(int t, int s, uint8_t *o)
{
    const fd_track *k;
    const mon_st *m;
    uint32_t now = q_ms();
    int i, nps = 0;
    if (t < 0 || t >= FD_NT || s < 0 || s >= FD_NMFX)
        return 0;
    k = &P.t[t], m = (const mon_st *)zs(t, s)->st;
    if (k->mfx[s] != MZ_MONITOR)
        return 0;
    memset(o, 0, FD_ZMON);
    for (i = 0; i < m->n; i++) {
        const mon_ev *e = &m->e[(m->head - 1 - i + 2 * FD_ZMONEV) % FD_ZMONEV];
        uint8_t *r = o + 32 + 12 * i;
        nps += e->vel && now - e->ms < 1000u;
        memcpy(r, &e->tick, 4), memcpy(r + 4, &e->len, 4);
        r[8] = e->pitch, r[9] = e->vel, r[10] = e->from, r[11] = (uint8_t)e->ms;
    }
    memcpy(o, &now, 4), o[4] = (uint8_t)m->n, o[8] = (uint8_t)(nps > 255 ? 255 : nps), o[12] = (uint8_t)(Q.playing != 0);
    memcpy(o + 16, m->snd, 16);
    return 1;
}
void z_monitor_clear(int t, int s)
{
    if (t >= 0 && t < FD_NT && s >= 0 && s < FD_NMFX && P.t[t].mfx[s] == MZ_MONITOR) {
        mon_st *m = (mon_st *)zs(t, s)->st;
        m->head = m->n = 0;
    }
}

/* TRANSPOSE: semitones and octaves; a note pushed past 0..127 is dropped */
static void tr_note(void *st, const float *v, const fd_znote *in, fd_zout *out)
{
    fd_znote n = *in;
    (void)st;
    if (!in->vel)
        return;
    if (roll(v[2])) {
        const int p = in->pitch + (int)lroundf(v[0]) + 12 * (int)lroundf(v[1]);
        if (p < 0 || p > 127)
            return;
        n.pitch = (uint8_t)p;
    }
    z_put(out, &n);
}
/* SCALE: a note not in the scale goes to the nearest note that is, up or down; a tie goes down. PULL DOWN: always down
 * to the nearest under it (version 1's, kept by an older project, core/store.c). FROM TRACK: the track's own scale, as its pads have
 * it (none: every note is in it); OWN: its ROOT and SCALE */
static void sc_note(void *st, const float *v, const fd_znote *in, fd_zout *out)
{
    fd_znote n = *in;
    const fd_track *k = &P.t[z_track(out)];
    (void)st;
    if (!in->vel)
        return;
    if (roll(v[3])) {
        const int own = v[0] >= 0.5f, root = own ? ((int)lroundf(v[1]) % 12 + 12) % 12 : m_t_root(k), scale = own ? (int)lroundf(v[2]) : m_t_scale(k);
        if (scale >= 0) {
            const int pc = ((in->pitch - root) % 12 + 12) % 12, p = in->pitch - pc + (v[4] >= 0.5f ? m_scale_deg(scale, pc) : m_scale_near(scale, pc));
            if (p < 0 || p > 127)
                return;
            n.pitch = (uint8_t)p;
        }
    }
    z_put(out, &n);
}
/* CHANCE: a note that fails the roll is dropped, and its end with it */
static void ch_note(void *st, const float *v, const fd_znote *in, fd_zout *out)
{
    (void)st;
    if (in->vel && roll(v[0]))
        z_put(out, in);
}
/* MONO: a new note ends the one before. When the newest ends and a key it took over is still held, that key sounds
 * again (the newest of them, as a mono synth does). Each key held keeps its velocity, clip and step for that, and when
 * it was struck last (at) and by a hand (own): when the clip's note on a hand's key is over, the key is as old as the
 * hand's strike again (815) */
#define MO_HELD 16
typedef struct { int8_t clip; uint8_t pitch, vel; int16_t step; uint32_t at, own; } mo_key;
typedef struct { int cur, n; uint32_t now; mo_key k[MO_HELD]; } mono_st;
_Static_assert(sizeof(mono_st) <= FD_ZST, "MONO's held keys fit its room");
static void mo_drop(mono_st *m, int pitch)
{
    int i;
    for (i = 0; i < m->n; i++)
        if (m->k[i].pitch == pitch) {
            memmove(&m->k[i], &m->k[i + 1], (size_t)(m->n - 1 - i) * sizeof m->k[0]);
            m->n--, i--;
        }
}
static void mo_note(void *st, const float *v, const fd_znote *in, fd_zout *out)
{
    mono_st *m = st;
    uint32_t own;
    int i;
    if (!in->vel) {
        const int cur = m->cur == in->pitch + 1;
        if (out->still) {                               /* somebody else has it down yet: the clip's part of it is over, and it goes back to where the other struck it */
            mo_key k;
            for (i = 0; i < m->n && m->k[i].pitch != in->pitch; i++)
                ;
            if (out->hand || i == m->n || m->k[i].clip < 0)
                return;
            k = m->k[i], k.clip = -1, k.at = k.own;
            for (; i > 0 && m->k[i - 1].at > k.at; i--)
                m->k[i] = m->k[i - 1];
            m->k[i] = k;
            if (i == m->n - 1)                          /* (the newest yet: it sounds on) */
                return;
        } else
            mo_drop(m, in->pitch);
        if (cur) {
            m->cur = 0;
            if (m->n) {                                 /* the newest key still held sounds again, after this one ends */
                const mo_key *h = &m->k[m->n - 1];
                fd_znote off = *in, back = *in;
                z_put(out, &off);
                back.pitch = h->pitch, back.vel = h->vel, back.clip = h->clip, back.step = h->step, back.slide = 0;
                if (zs(out->t, out->s)->straight && ZH[out->t][h->pitch])      /* (a clip's that CHANCE let past, and whose end left it to the hand, ends: the key has one note, and one end. Behind another effect each has its own) */
                    z_restrike(out, h->pitch);
                z_as_key(out, h->pitch);
                m->cur = h->pitch + 1;
                z_put(out, &back);
            }
        }
        return;
    }
    for (i = 0; i < m->n && m->k[i].pitch != in->pitch; i++)
        ;
    if (!roll(v[0])) {
        if (i < m->n && in->clip < 0)                   /* (a hand's, on a key the clip struck: it is the hand's from here) */
            m->k[i].clip = -1, m->k[i].own = m->k[i].at;
        z_put(out, in);
        return;
    }
    if (m->cur) {
        fd_znote off = *in;
        off.pitch = (uint8_t)(m->cur - 1), off.vel = 0, off.clip = -1;
        z_put(out, &off);
    }
    own = ++m->now;
    if (in->clip >= 0 && i < m->n)
        own = m->k[i].own;                              /* (where a hand struck it, if one has it down) */
    else if (in->clip >= 0 && zs(out->t, out->s)->straight && ZH[out->t][in->pitch])
        own = 0;                                        /* (.. past MONO, by CHANCE, or so long ago that it is forgotten here: under all the others) */
    mo_drop(m, in->pitch);
    if (m->n == MO_HELD)
        memmove(&m->k[0], &m->k[1], (MO_HELD - 1) * sizeof m->k[0]), m->n--;
    m->k[m->n].pitch = in->pitch, m->k[m->n].vel = in->vel, m->k[m->n].clip = in->clip, m->k[m->n].step = in->step, m->k[m->n].at = m->now, m->k[m->n].own = own, m->n++;
    m->cur = in->pitch + 1;
    z_put(out, in);
}
static void mo_reset(void *st) { ((mono_st *)st)->cur = ((mono_st *)st)->n = 0; }
/* HARMONIZE: the note, if ORIGINAL, and up to seven more at fixed intervals (0: none). One that fails the roll: the note alone */
static void ha_note(void *st, const float *v, const fd_znote *in, fd_zout *out)
{
    fd_znote n = *in;
    int i;
    (void)st;
    if (!in->vel)
        return;
    if (!roll(v[8])) {
        z_put(out, in);
        return;
    }
    if (v[0] >= 0.5f)
        z_put(out, in);
    n.from = (uint8_t)(ZF_SLOT + z_slot(out));
    for (i = 1; i <= 7; i++) {
        const int d = (int)lroundf(v[i]), p = in->pitch + d;
        if (d && p >= 0 && p <= 127)
            n.pitch = (uint8_t)p, z_put(out, &n);     /* (z_put passes over one it has put out already) */
    }
}

/* ------------------------------------------------------------------ ARP (docs/DEVICES-PLAN.md 2.1), OMX-27's
 * As the firmware (q7-2026-3, midifx_arpeggiator.cpp) does it, with SWING working and without its slips. The keys
 * held (ON, ONCE) or the set since all were let go (HOLD, 1-SHOT), eight at most, become a list in the PATTERN's
 * shape, walked one note an arp step; each pass of the whole pattern is OCT DIST further, OCTAVES passes. Beside its
 * values two patterns of sixteen steps (its data, 1.1.2): numbers 0..15 the mod pattern (AZ_*), 16..31 the
 * transpose pattern in semitones, each wrapping at its own length; every step uses up an arp note, a REST or a TIE
 * too. What it plays it ends itself, by its GATE; a key's end ends nothing it played. */
enum { AZ_PLAY, AZ_REST, AZ_TIE, AZ_REPEAT, AZ_LOOCT, AZ_HIOCT, AZ_PWR, AZ_CHORD, AZ_NOTE1, AZ_N = AZ_NOTE1 + 6 };
enum { AM_ON, AM_1SHOT, AM_ONCE, AM_HOLD };
enum { AP_UP, AP_DOWN, AP_UPDOWN, AP_DOWNUP, AP_UPANDDOWN, AP_DOWNANDUP, AP_CONV, AP_DIV, AP_CONDIV, AP_HIUP, AP_HIUPDOWN,
       AP_LOWUP, AP_LOWUPDOWN, AP_RAND, AP_RANDOTHER, AP_RANDONCE, AP_PLAYED, AP_N };
enum { AV_ARP_MODE, AV_PAT, AV_RATE, AV_OCTS, AV_DIST, AV_GATE, AV_SWING, AV_RESET, AV_QUANT, AV_VEL, AV_CHANCE, AV_MODLEN, AV_TRLEN };
#define ARP_WHOLE (16 * FD_STEP)                        /* a whole note in the clock's ticks */
static const uint8_t ARP_DEN[16] = { 1, 2, 3, 4, 5, 6, 8, 10, 12, 16, 20, 24, 32, 40, 48, 64 };
#define ARPK 8
#define ARPL 16
#define ARPS 24
typedef struct {
    uint8_t played[ARPK], pv[ARPK]; int npl;            /* the keys down now, in the order pressed, with their velocities */
    uint8_t hold[ARPK], hv[ARPK]; int nho;              /* the keys pressed since none was down */
    uint8_t list[ARPL]; int nl;                         /* the pattern's list over them */
    uint8_t prev[ARPL]; int nprev, nextidx, lastidx;    /* the list at the last step, which note was to come, which came */
    int lo, hi;                                         /* the lowest and the highest key */
    int pos, up, oct, rcount, rlast;                    /* the walk: where, which way, which pass; the random ones' count and last */
    int mpos, tpos, lastp, lastk, lastmod;              /* the two patterns' places; the note the last step played (-1 none), the key it was made of, its kind */
    int vel;                                            /* FIRST: the velocity of the first key of the set */
    int run, start, stop;                               /* playing; waiting for its QUANT line to start; to stop at the next step */
    int64_t org, k, next;                               /* where its steps count from, how many, the next one's tick */
    int8_t rate, mode, pat;                             /* the RATE its steps are counted at; the mode and pattern its list was made for */
    struct { uint8_t p; int64_t end; } snd[ARPS]; int nsnd;      /* what it sounds, and when each ends */
    int shown, shownt;                                  /* the steps last played, for its picture */
} arp_st;
_Static_assert(sizeof(arp_st) <= FD_ZST, "an arp's state fits its room");

static int arp_src(const arp_st *a, int mode, const uint8_t **k, const uint8_t **v)
{
    if (mode == AM_HOLD || mode == AM_1SHOT) {
        *k = a->hold, *v = a->hv;
        return a->nho;
    }
    *k = a->played, *v = a->pv;
    return a->npl;
}
/* the list a pattern walks (the firmware's sortNotes): the keys low to high (as played for AS PLAYED), shaped */
static void arp_build(arp_st *a, int mode, int pat)
{
    const uint8_t *k, *v;
    uint8_t s[ARPK];
    const int n = arp_src(a, mode, &k, &v);
    int i, j, m = 0;
    memcpy(s, k, (size_t)n);
    if (pat != AP_PLAYED)
        for (i = 1; i < n; i++)
            for (j = i; j > 0 && s[j] < s[j - 1]; j--) {
                const uint8_t x = s[j];
                s[j] = s[j - 1], s[j - 1] = x;
            }
    a->lo = a->hi = -1;
    if (n) {
        int lo = 127, hi = 0;
        for (i = 0; i < n; i++)
            lo = s[i] < lo ? s[i] : lo, hi = s[i] > hi ? s[i] : hi;
        a->lo = lo, a->hi = hi == lo ? lo + 12 : hi;
    }
    switch (pat) {
    case AP_DOWN: case AP_DOWNUP: case AP_DOWNANDUP:
        for (i = n - 1; i >= 0; i--) a->list[m++] = s[i];
        break;
    case AP_CONV: case AP_CONDIV: case AP_DIV: {
        uint8_t c[ARPK];
        int lo = 0, hi = n - 1, q = 0;
        while (lo <= hi) {
            c[q++] = s[lo++];
            if (lo <= hi)
                c[q++] = s[hi--];
        }
        for (i = 0; i < q; i++) a->list[m++] = pat == AP_DIV ? c[q - 1 - i] : c[i];
        break;
    }
    case AP_HIUP: case AP_HIUPDOWN: case AP_LOWUP: case AP_LOWUPDOWN: {
        const int hiroot = pat == AP_HIUP || pat == AP_HIUPDOWN, root = hiroot ? n - 1 : 0;
        if (n == 1)
            a->list[m++] = s[0];
        for (j = 0; j < n; j++) {                       /* the others from the root outward: HI-UP from the top down (BGBEBC), LOW-UP from the bottom up (CECGCB), as the plan has them (146) */
            i = hiroot ? n - 1 - j : j;
            if (i != root)
                a->list[m++] = s[root], a->list[m++] = s[i];
        }
        break;
    }
    case AP_RANDONCE:
        memcpy(a->list, s, (size_t)n), m = n;
        for (i = n - 1; i > 0; i--) {
            const int r = (int)(rnd() % (uint32_t)(i + 1));
            const uint8_t x = a->list[i];
            a->list[i] = a->list[r], a->list[r] = x;
        }
        break;
    default:
        memcpy(a->list, s, (size_t)n), m = n;
        break;
    }
    a->nl = m;
}
static void arp_restart(arp_st *a) { a->mpos = a->tpos = a->pos = a->oct = a->rcount = 0, a->up = 1, a->lastp = -1, a->rlast = -1; }
/* the place kept when keys change (the firmware's 1.9, without its slip): the note that was to come, or the nearest still there */
static void arp_keep(arp_st *a)
{
    int i, j, cand = -1;
    if (a->nprev < 2 || !a->nl)
        return;
    for (j = a->nextidx; j >= 0 && j < a->nprev && cand < 0; j += a->up ? 1 : -1)
        for (i = 0; i < a->nl; i++)
            if (a->list[i] == a->prev[j]) {
                cand = i;
                break;
            }
    if (cand >= 0)
        a->pos = cand;
}
static int arp_rate_ticks(int r) { r = r < 0 ? 0 : r > 15 ? 15 : r; return ARP_WHOLE / ARP_DEN[r]; }
static int64_t arp_step_at(const arp_st *a, const float *v, int64_t k)
{
    const int dur = arp_rate_ticks((int)lroundf(v[AV_RATE]));
    int64_t at = a->org + k * dur;
    if (k & 1)                                          /* SWING (stored but dead in the firmware): every second step late, by as much as half a step */
        at += (int64_t)(v[AV_SWING] * 0.5f * (float)dur);
    return at;
}
static void arp_off(arp_st *a, int i, fd_zout *out)
{
    fd_znote n;
    memset(&n, 0, sizeof n);
    n.pitch = a->snd[i].p, n.clip = -1, n.tick = Q.tick, n.from = (uint8_t)(ZF_SLOT + z_slot(out));
    a->snd[i] = a->snd[--a->nsnd];
    z_put(out, &n);
}
static void arp_play(arp_st *a, int key, int pitch, int vel, int64_t len, fd_zout *out)      /* key: the one it is made of, whose bend and pressure it has (807) */
{
    fd_znote n;
    int i;
    if (pitch < 0 || pitch > 127)
        return;                                         /* (outside the notes there are: not played) */
    for (i = 0; i < a->nsnd; i++)                       /* the same note again: what sounds ends first */
        if (a->snd[i].p == pitch) {
            arp_off(a, i, out);
            break;
        }
    if (a->nsnd >= ARPS)
        arp_off(a, 0, out);
    memset(&n, 0, sizeof n);
    n.pitch = (uint8_t)pitch, n.vel = (uint8_t)(vel < 1 ? 1 : vel > 127 ? 127 : vel), n.clip = -1, n.tick = Q.tick, n.len = (int32_t)len;
    n.from = (uint8_t)(ZF_SLOT + z_slot(out));
    a->snd[a->nsnd].p = (uint8_t)pitch, a->snd[a->nsnd].end = Q.tick + (len < 1 ? 1 : len), a->nsnd++;
    out->of = (uint8_t)((key & 127) + 1);
    z_put(out, &n);
    out->of = 0;
}
static void ar_note(void *st, const float *v, const fd_znote *in, fd_zout *out)
{
    arp_st *a = st;
    const int mode = (int)lroundf(v[AV_ARP_MODE]), pat = (int)lroundf(v[AV_PAT]), p = in->pitch & 127;
    int i, reset = 0;
    if (!in->vel) {
        if (last_one(out, a->played, a->npl, p))
            return;
        for (i = a->npl - 1; i >= 0; i--)
            if (a->played[i] == p) {
                memmove(a->played + i, a->played + i + 1, (size_t)(a->npl - i - 1)), memmove(a->pv + i, a->pv + i + 1, (size_t)(a->npl - i - 1));
                a->npl--;
                if (out->still)                         /* (the one it was struck by last) */
                    break;
            }
        arp_build(a, mode, pat);
        if ((mode == AM_ON || mode == AM_ONCE) && !a->npl)
            a->stop = 1;                                /* at its next step */
        else
            arp_keep(a);
        return;
    }
    if (!roll(v[AV_CHANCE])) {                          /* a note that fails goes straight through, not into the arp (the zone ends it) */
        z_put(out, in);
        return;
    }
    if (!a->run && !a->start) {                         /* it starts on its QUANT's next line */
        a->start = 1;
        arp_restart(a), reset = 1;
    }
    if (!a->npl) {                                      /* the first key of a set: its velocity, and the set begins again */
        a->vel = in->vel, a->nho = 0;
        arp_restart(a), reset = 1;
    } else if ((int)lroundf(v[AV_RESET]) == 1)          /* RESET NOTE: each key starts the pattern again */
        arp_restart(a), reset = 1;
    if (a->npl < ARPK)
        a->played[a->npl] = (uint8_t)p, a->pv[a->npl++] = in->vel;
    for (i = 0; i < a->nho && a->hold[i] != p; i++)
        ;
    if (i == a->nho && a->nho < ARPK)
        a->hold[a->nho] = (uint8_t)p, a->hv[a->nho++] = in->vel;
    arp_build(a, mode, pat);
    a->stop = 0;
    if ((mode == AM_ONCE || mode == AM_1SHOT) && !a->run && !a->start)
        a->start = 1, arp_restart(a), reset = 1;
    if (!reset && !a->start)
        arp_keep(a);
}
/* the walk (the firmware's): the next note's place in the list, and the pass. 0: the cycle is done (ONCE, 1-SHOT stop) */
static int arp_walk(arp_st *a, int mode, int pat, int octs, int once, int *idx)
{
    const int L = a->nl;
    int wrap = 0;
    if (pat == AP_RAND || pat == AP_RANDOTHER) {
        int r = (int)(rnd() % (uint32_t)L), g = 32;
        while (pat == AP_RANDOTHER && L > 1 && a->list[r] == a->rlast && g--)
            r = (int)(rnd() % (uint32_t)L);
        a->rlast = a->list[r], *idx = r;
        if (++a->rcount >= L)
            a->rcount = 0, wrap = 1;
        if (wrap && ++a->oct > octs - 1) {
            a->oct = 0;
            if (once)
                return 0;
        }
        return 1;
    }
    if (pat == AP_UPDOWN || pat == AP_DOWNUP || pat == AP_CONDIV || pat == AP_HIUPDOWN || pat == AP_LOWUPDOWN) {
        const int hl = pat == AP_HIUPDOWN || pat == AP_LOWUPDOWN;
        if (a->up) {
            if (a->pos >= L) {
                if (hl && L <= 4)
                    a->pos = 0, wrap = 1;
                else
                    a->up = 0, a->pos = L - 2;
            }
        }
        if (!a->up && a->pos < (hl ? 3 : 1))
            a->pos = 0, a->up = 1, wrap = 1;
    } else if (pat == AP_UPANDDOWN || pat == AP_DOWNANDUP) {
        if (a->up && a->pos >= L)
            a->up = 0, a->pos = L - 1;
        if (!a->up && a->pos < 0)
            a->pos = 0, a->up = 1, wrap = 1;
    } else if (a->pos >= L)
        a->pos = 0, wrap = 1;
    if (wrap) {
        if (++a->oct > octs - 1) {
            a->oct = 0;
            if (once)
                return 0;
        }
        if (pat == AP_RANDONCE)
            arp_build(a, mode, AP_RANDONCE);              /* (shuffled again each pass) */
    }
    *idx = a->pos < 0 ? 0 : a->pos >= L ? L - 1 : a->pos;
    a->pos += a->up ? 1 : -1;
    return 1;
}
static void ar_tick(void *st, const float *v, int64_t from, int64_t to, fd_zout *out)
{
    arp_st *a = st;
    const int16_t *b = P.t[z_track(out)].mblob[z_slot(out)];
    const int mode = (int)lroundf(v[AV_ARP_MODE]), pat = (int)lroundf(v[AV_PAT]), dist = (int)lroundf(v[AV_DIST]);
    const int octs = (int)lroundf(v[AV_OCTS]) < 1 ? 1 : (int)lroundf(v[AV_OCTS]), reset = (int)lroundf(v[AV_RESET]), vm = (int)lroundf(v[AV_VEL]);
    const int ml = (int)lroundf(v[AV_MODLEN]) < 1 ? 1 : (int)lroundf(v[AV_MODLEN]) > 16 ? 16 : (int)lroundf(v[AV_MODLEN]);
    const int tl = (int)lroundf(v[AV_TRLEN]) < 1 ? 1 : (int)lroundf(v[AV_TRLEN]) > 16 ? 16 : (int)lroundf(v[AV_TRLEN]);
    int i, guard = 64;
    for (i = 0; i < a->nsnd; i++)                       /* what has sounded its length ends */
        if (a->snd[i].end < to)
            arp_off(a, i--, out);
    if (mode != a->mode || pat != a->pat) {             /* a mode or pattern turned to: its list again, from the keys it now reads */
        a->mode = (int8_t)mode, a->pat = (int8_t)pat;
        arp_build(a, mode, pat), arp_keep(a);
        if ((mode == AM_ON || mode == AM_ONCE) && !a->npl)
            a->stop = 1;                                /* (out of HOLD with no key down: it stops) */
    }
    {
        const int r = (int)lroundf(v[AV_RATE]);
        if (a->run && r != a->rate) {                   /* a new RATE: its steps count again from the step to come, not from where it began */
            a->org += a->k * arp_rate_ticks(a->rate), a->k = 0;
            a->next = arp_step_at(a, v, 0);
        }
        a->rate = (int8_t)r;
    }
    if (a->start) {                                     /* waiting for its QUANT line: OFF at once, GLOBAL a 16th, else its rate */
        const int q = (int)lroundf(v[AV_QUANT]);
        const int64_t g0 = q_grid0(), unit = q <= 0 ? 0 : q == 1 ? FD_STEP : arp_rate_ticks(q - 2);
        int64_t at = from;
        if (unit > 0)
            at = g0 + (from - g0 + unit - 1) / unit * unit;
        if (at < to) {
            a->start = 0, a->run = 1, a->org = at, a->k = 0, a->next = at;
        }
    }
    while (a->run && a->next < to && guard--) {
        const int dur = (int)(arp_step_at(a, v, a->k + 1) - arp_step_at(a, v, a->k));
        const float gate = 0.02f + v[AV_GATE] * 1.98f;
        const uint8_t *pk, *pvv;
        const int npk = arp_src(a, mode, &pk, &pvv);
        if (a->stop || !a->nl) {                        /* asked to stop, or nothing to play: it stops on this step */
            a->run = 0, a->stop = 0;
            break;
        }
        {
            const int mk = b[a->mpos % ml] < 0 || b[a->mpos % ml] >= AZ_N ? AZ_PLAY : b[a->mpos % ml], tr = b[16 + a->tpos % tl];
            int idx = 0, ties = 0, note, vel, didreset = 0;
            int64_t len;
            if (!arp_walk(a, mode, pat, octs, mode == AM_ONCE || mode == AM_1SHOT, &idx)) {
                a->run = 0;                             /* ONCE, 1-SHOT: one cycle, and it stops */
                break;
            }
            note = a->list[idx];
            for (i = 1; i < 16; i++) {                  /* the TIE steps after this one: it runs on through them */
                if (b[(a->mpos + i) % ml] != AZ_TIE)
                    break;
                ties++;
            }
            if (ml == 1 && b[0] == AZ_TIE)
                ties = 15;
            len = (int64_t)(gate * (float)dur * (float)(1 + ties));
            vel = vm == 0 ? a->vel : 100;
            if (vm == 1)                                /* EACH: the key's own */
                for (i = 0; i < npk; i++)
                    if (pk[i] == note)
                        vel = pvv[i];
            a->shown = a->mpos % ml, a->shownt = a->tpos % tl;
            switch (mk == AZ_REPEAT && (a->lastmod == AZ_PWR || a->lastmod == AZ_CHORD) ? a->lastmod : mk) {
            case AZ_REST: case AZ_TIE:
                break;
            case AZ_REPEAT:
                if (a->lastp >= 0)
                    arp_play(a, a->lastk, a->lastp + tr + a->oct * dist, vel, len, out);
                break;
            case AZ_LOOCT: case AZ_HIOCT: {             /* (without the pass's octaves, as the firmware) */
                const int q = (mk == AZ_LOOCT ? a->lo - 12 : a->hi + 12) + tr;
                arp_play(a, mk == AZ_LOOCT ? a->lo : a->hi, q, vel, len, out);
                a->lastp = q - tr, a->lastk = mk == AZ_LOOCT ? a->lo : a->hi;
                break;
            }
            case AZ_PWR:
                if (a->nl > 1) {
                    arp_play(a, a->lo, a->lo + tr + a->oct * dist, vel, len, out), arp_play(a, a->hi, a->hi + tr + a->oct * dist, vel, len, out);     /* each pass by OCT DIST, as every step (146) */
                    a->lastp = -1, a->lastmod = AZ_PWR;
                    break;
                }
                /* fall through: one key plays as it was played */
            case AZ_PLAY:
                arp_play(a, note, note + tr + a->oct * dist, vel, len, out);
                a->lastp = a->lastk = note, a->lastmod = AZ_PLAY;
                break;
            case AZ_CHORD:
                for (i = 0; i < a->nl; i++)
                    arp_play(a, a->list[i], a->list[i] + tr + a->oct * dist, vel, len, out);
                a->lastp = a->lastk = a->nl ? a->list[a->nl - 1] : -1, a->lastmod = AZ_CHORD;
                break;
            default: {                                  /* NOTE 1 to NOTE 6: that key in the order pressed */
                const int kk = mk - AZ_NOTE1;
                if (kk < npk)
                    arp_play(a, pk[kk], pk[kk] + tr + a->oct * dist, vel, len, out);
                break;
            }
            }
            if (++a->mpos > ml - 1) {
                if (reset == 2)
                    arp_restart(a), didreset = 1;
                a->mpos = 0;
            }
            if (!didreset && ++a->tpos > tl - 1) {
                if (reset == 3)
                    arp_restart(a), didreset = 1;
                a->tpos = 0;
            }
            if (!didreset) {
                a->nextidx = a->nl ? ((a->pos < 0 ? 0 : a->pos) + a->nl) % a->nl : 0, a->lastidx = idx;
                memcpy(a->prev, a->list, sizeof a->prev), a->nprev = a->nl;
            }
        }
        a->k++;
        a->next = arp_step_at(a, v, a->k);
    }
}
static void ar_reset(void *st)
{
    arp_st *a = st;
    memset(a, 0, sizeof *a);
    arp_restart(a);
    a->lastmod = AZ_PLAY;
}
/* its picture's: 0 the mod step played +1 (0: none), 1 the transpose step +1, 2 how many keys, 3 runs, 4 the pass,
 * 8.. the keys low to high (8 at most), 16.. the list it walks, as the keys' places low to high +1 (16 at most) */
static int ar_view(const void *st, uint8_t *o)
{
    const arp_st *a = st;
    uint8_t s[ARPK];
    int i, j, n = a->nho > a->npl ? a->nho : a->npl;
    const uint8_t *k = a->nho >= a->npl ? a->hold : a->played;
    o[0] = (uint8_t)(a->run ? a->shown + 1 : 0), o[1] = (uint8_t)(a->run ? a->shownt + 1 : 0), o[3] = (uint8_t)a->run, o[4] = (uint8_t)a->oct;
    memcpy(s, k, (size_t)n);
    for (i = 1; i < n; i++)
        for (j = i; j > 0 && s[j] < s[j - 1]; j--) {
            const uint8_t x = s[j];
            s[j] = s[j - 1], s[j - 1] = x;
        }
    o[2] = (uint8_t)n;
    for (i = 0; i < n; i++)
        o[8 + i] = s[i];
    for (i = 0; i < a->nl && i < 16; i++)
        for (j = 0; j < n; j++)
            if (s[j] == a->list[i])
                o[16 + i] = (uint8_t)(j + 1);
    return 1;
}
/* ------------------------------------------------------------------ REPEAT (2.2), OMX-27's: each held note struck again
 * and again at a rate, each on its own clock. The note itself is not played: every strike is a repeat, the first at
 * once (or on its QUANT line). REPEATS strikes in ONCE and 1-SHOT; in ON and HOLD on and on. FADE VEL and FADE RATE go
 * from START at the first strike to END at the last counted one (the firmware's begins a step before START; not here) */
enum { RV_MODE, RV_RATE, RV_HZ, RV_COUNT, RV_GATE, RV_QUANT, RV_FVEL, RV_VS, RV_VE, RV_FRATE, RV_RS, RV_RE, RV_CHANCE, RV_HS, RV_HE };
#define RPN 16
typedef struct { uint8_t p, vel, on, wait; int hit; int64_t next; } rp_ent;
typedef struct {
    rp_ent e[RPN];
    uint8_t down[16]; int ndown;                        /* the keys held */
    struct { uint8_t p; int64_t end; } snd[ARPS]; int nsnd;
    int last;                                           /* the last strike's count, for its picture */
} rp_st;
_Static_assert(sizeof(rp_st) <= FD_ZST, "a repeat's state fits its room");
static float hz_of(float v) { return 0.1f * powf(500.0f, v < 0 ? 0 : v > 1 ? 1 : v); }     /* 0.1 to 50 Hz */
static void rp_off(rp_st *r, int i, fd_zout *out)
{
    fd_znote n;
    memset(&n, 0, sizeof n);
    n.pitch = r->snd[i].p, n.clip = -1, n.tick = Q.tick, n.from = (uint8_t)(ZF_SLOT + z_slot(out));
    r->snd[i] = r->snd[--r->nsnd];
    z_put(out, &n);
}
static void rp_play(rp_st *r, int pitch, int vel, int64_t len, fd_zout *out)
{
    fd_znote n;
    int i;
    for (i = 0; i < r->nsnd; i++)
        if (r->snd[i].p == pitch) {
            rp_off(r, i, out);
            break;
        }
    if (r->nsnd >= ARPS)
        rp_off(r, 0, out);
    memset(&n, 0, sizeof n);
    n.pitch = (uint8_t)pitch, n.vel = (uint8_t)(vel < 1 ? 1 : vel > 127 ? 127 : vel), n.clip = -1, n.tick = Q.tick, n.len = (int32_t)len;
    n.from = (uint8_t)(ZF_SLOT + z_slot(out));
    r->snd[r->nsnd].p = (uint8_t)pitch, r->snd[r->nsnd].end = Q.tick + (len < 1 ? 1 : len), r->nsnd++;
    z_put(out, &n);
}
static void rp_note(void *st, const float *v, const fd_znote *in, fd_zout *out)
{
    rp_st *r = st;
    const int mode = (int)lroundf(v[RV_MODE]), p = in->pitch & 127, bit = 1 << (p & 7);
    int i, free = -1;
    if (!in->vel) {
        if (out->still || !(r->down[p >> 3] & bit))
            return;
        r->down[p >> 3] &= (uint8_t)~bit, r->ndown--;
        if (mode == AM_ON)                              /* ON: its repeats end with it (the last sounds its gate) */
            for (i = 0; i < RPN; i++)
                if (r->e[i].on && r->e[i].p == p)
                    r->e[i].on = 0;
        if (mode == AM_ONCE && !r->ndown)               /* ONCE: the last key up stops them all */
            for (i = 0; i < RPN; i++)
                r->e[i].on = 0;
        return;
    }
    if (!roll(v[RV_CHANCE])) {
        z_put(out, in);
        return;
    }
    if (!r->ndown && mode != AM_1SHOT)                  /* the first key of a set: what repeated before stops */
        for (i = 0; i < RPN; i++)
            r->e[i].on = 0;
    if (!(r->down[p >> 3] & bit))
        r->down[p >> 3] |= (uint8_t)bit, r->ndown++;
    for (i = 0; i < RPN; i++) {
        if (r->e[i].on && r->e[i].p == p)               /* the same key again: it starts again */
            free = i;
        if (free < 0 && !r->e[i].on)
            free = i;
    }
    if (free < 0)
        return;                                         /* sixteen repeat already */
    {
        rp_ent *e = &r->e[free];
        const int q = (int)lroundf(v[RV_QUANT]);
        const int64_t g0 = q_grid0(), unit = q <= 0 ? 0 : q == 1 ? FD_STEP : arp_rate_ticks(q - 2);
        e->p = (uint8_t)p, e->vel = in->vel, e->on = 1, e->hit = 0;
        e->next = unit > 0 ? g0 + (Q.tick - g0 + unit - 1) / unit * unit : Q.tick;
    }
}
static void rp_tick(void *st, const float *v, int64_t from, int64_t to, fd_zout *out)
{
    rp_st *r = st;
    const int mode = (int)lroundf(v[RV_MODE]), rate = (int)lroundf(v[RV_RATE]), n = (int)lroundf(v[RV_COUNT]) < 1 ? 1 : (int)lroundf(v[RV_COUNT]);
    const float gate = 0.02f + v[RV_GATE] * 1.98f, tps = P.bpm / 60.0f * 4.0f * FD_STEP;      /* the clock's ticks a second */
    int i;
    (void)from;
    for (i = 0; i < r->nsnd; i++)
        if (r->snd[i].end < to)
            rp_off(r, i--, out);
    for (i = 0; i < RPN; i++)                           /* the mode changed under it (HOLD to ON or ONCE): what ON or ONCE would have stopped stops (docs/M0-AUDIT.md 146) */
        if (r->e[i].on && ((mode == AM_ON && !(r->down[r->e[i].p >> 3] >> (r->e[i].p & 7) & 1)) || (mode == AM_ONCE && !r->ndown)))
            r->e[i].on = 0;
    for (i = 0; i < RPN; i++) {
        rp_ent *e = &r->e[i];
        int guard = 16;
        while (e->on && e->next < to && guard--) {
            const float f = n > 1 ? (float)(e->hit < n - 1 ? e->hit : n - 1) / (float)(n - 1) : 0;      /* START to END over the strikes counted */
            int vel = e->vel;
            float d;
            if (v[RV_FVEL] >= 0.5f)
                vel = (int)lroundf((float)e->vel * (v[RV_VS] + (v[RV_VE] - v[RV_VS]) * f));
            if (rate == 0) {                            /* HZ */
                const float hz = v[RV_FRATE] >= 0.5f ? hz_of(v[RV_HS]) + (hz_of(v[RV_HE]) - hz_of(v[RV_HS])) * f : hz_of(v[RV_HZ]);
                d = tps / (hz < 0.1f ? 0.1f : hz);
            } else if (v[RV_FRATE] >= 0.5f) {           /* the time between strikes goes from START's to END's */
                const float a = (float)arp_rate_ticks((int)lroundf(v[RV_RS])), b = (float)arp_rate_ticks((int)lroundf(v[RV_RE]));
                d = a + (b - a) * f;
            } else
                d = (float)arp_rate_ticks(rate - 1);
            if (d < 1)
                d = 1;
            if (vel > 0)
                rp_play(r, e->p, vel, (int64_t)(d * gate), out);
            r->last = ++e->hit;
            e->next += (int64_t)d;
            if ((mode == AM_ONCE || mode == AM_1SHOT) && e->hit >= n)
                e->on = 0;
        }
    }
}
static void rp_reset(void *st) { memset(st, 0, sizeof(rp_st)); }
static int rp_view(const void *st, uint8_t *o)
{
    const rp_st *r = st;
    int i, n = 0;
    for (i = 0; i < RPN; i++)
        n += r->e[i].on;
    o[0] = (uint8_t)n, o[1] = (uint8_t)(r->last > 255 ? 255 : r->last);
    return 1;
}

/* ------------------------------------------------------------------ CHORD (2.3), OMX-27's: a note becomes a chord.
 * BASIC: one of 37 chords on the note (CUSTOM's six offsets in its data, 1.1.2), the BALANCE table saying how loud each
 * tone is and in which octave. INTERVAL: stacked thirds from the note's degree in a scale, then voiced. A note that
 * fails CHANCE plays alone. The chord's notes end with the note (the zone keeps them). Velocity: the note's own, times
 * the balance (the firmware plays at 100 whatever came in) */
enum { CV_TYPE, CV_CHORD, CV_BAL, CV_FROM, CV_ROOT, CV_SCALE, CV_NOTES, CV_DEG, CV_OCT, CV_TPS, CV_SPREAD, CV_ROT, CV_VOICE, CV_UPDN, CV_QUART, CV_CHANCE };
#define NCHORD 37
static const int8_t CHORDS[NCHORD][3] = {
    { 4, 7, -1 }, { 3, 7, -1 }, { 2, 7, -1 }, { 5, 7, -1 }, { 3, 6, -1 }, { 4, 6, -1 }, { 4, 8, -1 }, { 4, 14, -1 },
    { 3, 6, 9 }, { 3, 6, 10 }, { 3, 7, 8 }, { 3, 7, 9 }, { 3, 7, 10 }, { 3, 7, 11 }, { 3, 7, 14 }, { 3, 8, 10 },
    { 3, 10, 13 }, { 3, 10, 14 }, { 4, 5, 9 }, { 4, 6, 10 }, { 4, 6, 11 }, { 4, 6, 14 }, { 4, 7, 8 }, { 4, 7, 9 },
    { 4, 7, 10 }, { 4, 7, 11 }, { 4, 7, 14 }, { 4, 8, 10 }, { 4, 10, 13 }, { 4, 11, 14 }, { 4, 11, 21 }, { 5, 7, 8 },
    { 5, 7, 10 }, { 5, 8, 13 }, { 5, -1, -1 }, { 7, -1, -1 }, { -1, -1, -1 },
};
static const int8_t BAL[23][3] = {
    { -10, -10, -10 }, { 0, -10, -10 }, { 0, 0, -10 }, { 0, 0, 0 }, { 0, 0, 0 }, { -10, 0, 0 }, { -1, 0, 0 }, { -1, -10, 0 },
    { -1, -1, 0 }, { -1, -1, -10 }, { -1, -1, -1 }, { -10, -1, -1 }, { 0, -1, -1 }, { 0, -10, -1 }, { 0, 0, -1 }, { 0, 0, -10 },
    { 0, 0, 0 }, { -10, 0, 0 }, { 1, 0, 0 }, { 1, -10, 0 }, { 1, 1, 0 }, { 1, 1, -10 }, { 1, 1, 1 },
};
#define CD_HELD 8
typedef struct { uint8_t pitch, vel, hit, np, p[6]; int8_t clip; int16_t step; } cd_key;      /* a key held: what it made (hit: it passed CHANCE) */
typedef struct { uint8_t n, p[6], v[6]; cd_key held[CD_HELD]; uint8_t nheld; } cd_st;         /* the last chord made, for the page's picture; the keys held */
static struct { uint8_t p[6]; int n; } *g_cd_dry;     /* set: the notes a chord would be are only counted here (cd_tick) */
static void cd_put(cd_st *c, fd_zout *out, const fd_znote *in, int pitch, int vel)
{
    fd_znote n = *in;
    if (pitch < 0 || pitch > 127 || vel < 1)
        return;
    if (g_cd_dry) {
        if (g_cd_dry->n < 6)
            g_cd_dry->p[g_cd_dry->n++] = (uint8_t)pitch;
        return;
    }
    if (c->n < 6)
        c->p[c->n] = (uint8_t)pitch, c->v[c->n] = (uint8_t)(vel > 127 ? 127 : vel), c->n++;
    n.pitch = (uint8_t)pitch, n.vel = (uint8_t)(vel > 127 ? 127 : vel), n.from = (uint8_t)(ZF_SLOT + z_slot(out));
    z_put(out, &n);
}
static void cd_make(void *st, const float *v, const fd_znote *in, fd_zout *out);
static void cd_note(void *st, const float *v, const fd_znote *in, fd_zout *out)
{
    cd_st *cs = st;
    int i, hit;
    if (!in->vel) {                                     /* a key let go: no longer held */
        uint8_t keys[CD_HELD];
        for (i = 0; i < cs->nheld; i++)
            keys[i] = cs->held[i].pitch;
        if (last_one(out, keys, cs->nheld, in->pitch))
            return;
        for (i = 0; i < cs->nheld; i++)
            if (cs->held[i].pitch == in->pitch) {
                cs->held[i] = cs->held[--cs->nheld];
                break;
            }
        return;
    }
    hit = roll(v[CV_CHANCE]);
    if (!hit)
        z_put(out, in);
    else
        cd_make(st, v, in, out);
    if (cs->nheld < CD_HELD) {                          /* kept, so a change of what it makes strikes the chord again (cd_tick) */
        cd_key *h = &cs->held[cs->nheld++];
        h->pitch = in->pitch, h->vel = in->vel, h->hit = (uint8_t)hit, h->clip = in->clip, h->step = in->step;
        h->np = hit ? cs->n : 0;
        memcpy(h->p, cs->p, sizeof h->p);
    }
}
/* the chord a key makes, put out (or, with g_cd_dry, only counted) */
static void cd_make(void *st, const float *v, const fd_znote *in, fd_zout *out)
{
    const fd_track *k = &P.t[z_track(out)];
    const int16_t *b = k->mblob[z_slot(out)];
    cd_st *cs = st;
    int i;
    if (!g_cd_dry)
        cs->n = 0;
    if ((int)lroundf(v[CV_TYPE]) != 1) {                /* BASIC; MANUAL: CUSTOM's six notes, its own mode */
        const int c = (int)lroundf(v[CV_TYPE]) == 2 ? NCHORD - 1 : (int)lroundf(v[CV_CHORD]), bal = (int)lroundf(v[CV_BAL]), row = bal / 10 > 22 ? 22 : bal / 10;
        const float t = (float)(bal - row * 10) / 10.0f;
        int nt[6], m = 0;
        nt[m++] = in->pitch;
        if (c >= 0 && c < NCHORD - 1) {
            for (i = 0; i < 3; i++)
                if (CHORDS[c][i] >= 0)
                    nt[m++] = in->pitch + CHORDS[c][i];
        } else {                                        /* CUSTOM: six offsets from the note; the first always, the rest where not 0 */
            m = 0;
            nt[m++] = in->pitch + b[0];
            for (i = 1; i < 6; i++)
                if (b[i])
                    nt[m++] = in->pitch + b[i];
        }
        for (i = 0; i < m; i++) {
            float mult = 1;
            int p = nt[i];
            if (i >= 1 && i <= 3) {                     /* the balance: whether the tone sounds, how loud, in which octave */
                const int cur = BAL[row][i - 1], nx = row < 22 ? BAL[row + 1][i - 1] : cur;
                const int ty = t > 0 && nx > -10 ? nx : cur;
                const float v1 = cur <= -10 ? 0.0f : 1.0f, v2 = nx <= -10 ? 0.0f : 1.0f;
                mult = v1 + t * (v2 - v1);
                if (ty <= -10)
                    continue;
                p += 12 * ty;
            }
            cd_put(cs, out, in, p, (int)((float)in->vel * mult));
        }
        return;
    }
    {                                                   /* INTERVAL: thirds stacked in the scale from the note's degree, voiced */
        const int own = v[CV_FROM] >= 0.5f, root = own ? ((int)lroundf(v[CV_ROOT]) % 12 + 12) % 12 : m_t_root(k), sc = own ? (int)lroundf(v[CV_SCALE]) : m_t_scale(k);
        int8_t iv[12];
        int nv = sc >= 0 ? m_scale_iv(sc, iv) : 0, deg, n = (int)lroundf(v[CV_NOTES]), d[6], o[6], c, j;
        const int pc = ((in->pitch - root) % 12 + 12) % 12, voice = (int)lroundf(v[CV_VOICE]);
        int notes[6];
        if (nv <= 0) {                                  /* no scale: every semitone a degree */
            for (nv = 0; nv < 12; nv++)
                iv[nv] = (int8_t)nv;
        }
        if (nv == 12)
            deg = pc;
        else {                                          /* the note's degree, or the nearer neighbour's (the lower on a tie) */
            int best = 0, bd = 99;
            for (j = 0; j < nv; j++) {
                const int dd = abs(iv[j] - pc) < 12 - abs(iv[j] - pc) ? abs(iv[j] - pc) : 12 - abs(iv[j] - pc);
                if (dd < bd || (dd == bd && iv[j] < iv[best]))
                    bd = dd, best = j;
            }
            deg = best;
        }
        deg += (int)lroundf(v[CV_DEG]);                 /* (DEGREE: so many degrees further; in the firmware the note's own degree overwrites it) */
        n = n < 1 ? 1 : n > 4 ? 4 : n;
        for (c = 0; c < n; c++)
            d[c] = deg + 2 * c, o[c] = 0;
        switch (voice) {
        case 1: if (n > 1) d[1] = deg + 4; if (n > 2) d[2] = deg + 4, o[2] = 1, c = 3; break;      /* POWER */
        case 2: if (n > 1) d[1] = deg + 1; break;     /* SUS2 */
        case 3: if (n > 1) d[1] = deg + 3; break;     /* SUS4 */
        case 4: if (n > 1) d[1] = deg + 1; if (n > 2) d[2] = deg + 3; break;      /* SUS24 */
        case 5: d[c] = deg + 5, o[c] = 0, c++; break; /* +6 */
        case 6: d[c] = deg + 5, o[c] = 0, c++, d[c] = deg + 8, o[c] = 0, c++; break;      /* +6+9 */
        case 7:                                         /* KB11, Kenny Barron's */
            if (n > 1) d[1] = deg + 4, c = 2;
            if (n > 2) d[2] = deg + 8, c = 3;
            if (n > 3) d[3] = deg + 9, d[4] = deg + 6, o[4] = 1, d[5] = deg + 10, o[5] = 1, c = 6;
            break;
        default: break;
        }
        for (j = 0; j < c; j++) {                       /* degree to pitch: the scale walked round, an octave a turn */
            const int dj = d[j] < 0 ? 0 : d[j];
            notes[j] = in->pitch - pc + iv[dj % nv] + 12 * (dj / nv) + 12 * (o[j] + (int)lroundf(v[CV_OCT]));
        }
        if (v[CV_QUART] >= 0.5f) {                      /* QUARTAL: the first up two octaves, the third up one, the fourth down one */
            if (c > 0) notes[0] += 24;
            if (c > 2) notes[2] += 12;
            if (c > 3) notes[3] -= 12;
        }
        if (v[CV_UPDN] >= 0.5f)
            for (j = 0; j < c; j++) notes[j] += j & 1 ? 12 : -12;
        {
            const int sp = (int)lroundf(v[CV_SPREAD]);
            for (j = 0; j < c; j++)
                if (sp < 0 ? !(j & 1) : sp > 0 && (j & 1)) notes[j] += 12 * sp;
        }
        {
            const int r = (int)lroundf(v[CV_ROT]) % (c ? c : 1);
            for (j = 0; j < r; j++) notes[j] += 12;
        }
        for (j = 0; j < c; j++)
            cd_put(cs, out, in, notes[j] + (int)lroundf(v[CV_TPS]), in->vel);
    }
}

/* a key held whose chord would now be other notes (BALANCE crossing a step, another CHORD, a lock): its chord ends and
 * is struck again as it is now (the owner, 7 December 2026: turning BALANCE retriggers each time the notes change) */
static int cd_same(const uint8_t *a, int na, const uint8_t *b, int nb)
{
    int i, j;
    if (na != nb)
        return 0;
    for (i = 0; i < na; i++) {
        for (j = 0; j < nb && b[j] != a[i]; j++)
            ;
        if (j == nb)
            return 0;
    }
    return 1;
}
static void cd_tick(void *st, const float *v, int64_t from, int64_t to, fd_zout *out)
{
    cd_st *cs = st;
    int i;
    (void)from, (void)to;
    for (i = 0; i < cs->nheld; i++) {
        cd_key *h = &cs->held[i];
        struct { uint8_t p[6]; int n; } dry;
        fd_znote n;
        if (!h->hit)
            continue;
        memset(&n, 0, sizeof n);
        n.pitch = h->pitch, n.vel = h->vel, n.clip = h->clip, n.step = h->step, n.tick = Q.tick, n.from = ZF_PAD;
        dry.n = 0, g_cd_dry = (void *)&dry;
        cd_make(st, v, &n, out);
        g_cd_dry = 0;
        if (cd_same(dry.p, dry.n, h->p, h->np))
            continue;
        z_restrike(out, h->pitch);                      /* what it made ends */
        {
            fd_zout q = *out;
            z_as_key(&q, h->pitch);
            cd_make(st, v, &n, &q);
        }
        h->np = cs->n;
        memcpy(h->p, cs->p, sizeof h->p);
    }
}
static void cd_reset(void *st) { memset(st, 0, sizeof(cd_st)); }
static int cd_view(const void *st, uint8_t *o)          /* the last chord: how many, then each one's pitch and velocity */
{
    const cd_st *c = st;
    int i;
    o[0] = c->n;
    for (i = 0; i < c->n; i++)
        o[1 + i] = c->p[i], o[7 + i] = c->v[i];
    return 1;
}

/* ------------------------------------------------------------------ RANDOM NOTE (2.5), OMX-27's randomizer. A note
 * moved by a few semitones and octaves, its velocity by some, held back a little (DELAY), held longer (LENGTH: up to
 * so many times as long, for any note, not the sequencer's alone). It plays what it puts out itself, so it can be
 * late and long; the note's end ends it. A note that fails CHANCE goes through as it came */
enum { RN_NMIN, RN_NMAX, RN_OMIN, RN_OMAX, RN_VMIN, RN_VMAX, RN_LEN, RN_DMIN, RN_DMAX, RN_CHANCE };
#define RNN 16
typedef struct { uint8_t key, p, vel, state; int mult; int64_t at, start; } rn_ent;   /* state 1: waiting to start at `at` (start: when its key went down); 2 sounding; 3 ending at `at`;
                                                                                       * 4: waiting to start at `at`, its key already up (start: how long it was down) */
typedef struct { rn_ent e[RNN]; } rn_st;
_Static_assert(sizeof(rn_st) <= FD_ZST, "a random note's state fits its room");
static const uint8_t RN_DEN[17] = { 0, 64, 48, 40, 32, 24, 20, 16, 12, 10, 8, 6, 5, 4, 3, 2, 1 };
static int rint_in(int lo, int hi) { return hi <= lo ? lo : lo + (int)(rnd() % (uint32_t)(hi - lo + 1)); }
static float rfl(void) { return (float)(rnd() % 100001u) / 100000.0f; }
static void rn_start(rn_ent *e, fd_zout *out)
{
    fd_znote n;
    const uint8_t was = out->in;
    memset(&n, 0, sizeof n);
    n.pitch = e->p, n.vel = e->vel, n.clip = -1, n.tick = Q.tick, n.from = (uint8_t)(ZF_SLOT + z_slot(out));
    e->state = 2, e->start = Q.tick;
    out->in = ZIN_SELF, out->of = (uint8_t)(e->key + 1);
    z_put(out, &n);
    out->in = was, out->of = 0;
}
static void rn_end(rn_ent *e, fd_zout *out)
{
    fd_znote n;
    const uint8_t was = out->in;
    memset(&n, 0, sizeof n);
    n.pitch = e->p, n.clip = -1, n.tick = Q.tick;
    e->state = 0;
    out->in = ZIN_SELF;
    z_put(out, &n);
    out->in = was;
}
static void rn_note(void *st, const float *v, const fd_znote *in, fd_zout *out)
{
    rn_st *r = st;
    int i;
    if (!in->vel) {
        int last = -1, more = 0;
        for (i = 0; i < RNN && out->still; i++)         /* (as last_one: only what was struck last, and never all) */
            if ((r->e[i].state == 1 || r->e[i].state == 2) && r->e[i].key == in->pitch && (more++, last < 0 || r->e[i].start >= r->e[last].start))
                last = i;
        if (out->still && more < 2)
            return;
        for (i = 0; i < RNN; i++) {
            rn_ent *e = &r->e[i];
            if (!e->state || e->key != in->pitch || e->state >= 3 || (out->still && i != last))
                continue;
            if (e->state == 1)                          /* not begun yet: it still begins when its delay is up, and lasts as long as its key was down (docs/M0-AUDIT.md 174) */
                e->state = 4, e->start = Q.tick - e->start < 1 ? 1 : Q.tick - e->start;
            else if (e->mult > 1)
                e->state = 3, e->at = e->start + (Q.tick - e->start) * e->mult;
            else
                rn_end(e, out);
        }
        return;
    }
    if (!roll(v[RN_CHANCE])) {
        z_put(out, in);
        return;
    }
    for (i = 0; i < RNN && r->e[i].state; i++)
        ;
    if (i == RNN) {
        z_put(out, in);                                 /* sixteen are busy: this one as it came */
        return;
    }
    {
        rn_ent *e = &r->e[i];
        const int oc = rint_in(-(int)lroundf(v[RN_OMIN]), (int)lroundf(v[RN_OMAX]));
        int p = rint_in(in->pitch - (int)lroundf(v[RN_NMIN]), in->pitch + (int)lroundf(v[RN_NMAX])) + 12 * oc;
        int vel = rint_in(in->vel - (int)lroundf(v[RN_VMIN]), in->vel + (int)lroundf(v[RN_VMAX]));
        const int lp = (int)lroundf(v[RN_LEN] * 100.0f), d1 = (int)lroundf(v[RN_DMIN]), d2 = (int)lroundf(v[RN_DMAX]);
        int64_t delay = 0;
        p = p < 0 ? 0 : p > 127 ? 127 : p, vel = vel < 1 ? 1 : vel > 127 ? 127 : vel;
        e->key = in->pitch, e->p = (uint8_t)p, e->vel = (uint8_t)vel;
        e->mult = lp > 0 ? 1 + (int)(rnd() % (uint32_t)lp) * 15 / 100 : 1;      /* LENGTH: held up to sixteen times as long */
        if (d1 > 0 && d2 > 0) {                         /* both: a rate between the two, drawn */
            const float a = (float)RN_DEN[d1 < d2 ? d2 : d1], bb = (float)RN_DEN[d1 < d2 ? d1 : d2], rate = a + (bb - a) * rfl();
            delay = (int64_t)((float)ARP_WHOLE / (rate < 1 ? 1 : rate));
        } else if (d1 > 0 || d2 > 0)                    /* one: up to that long */
            delay = (int64_t)((float)ARP_WHOLE / (float)RN_DEN[d1 > 0 ? d1 : d2] * rfl());
        if (delay > 0)
            e->state = 1, e->at = Q.tick + delay, e->start = Q.tick;
        else
            rn_start(e, out);
    }
}
static void rn_tick(void *st, const float *v, int64_t from, int64_t to, fd_zout *out)
{
    rn_st *r = st;
    int i;
    (void)v, (void)from;
    for (i = 0; i < RNN; i++) {
        rn_ent *e = &r->e[i];
        if (e->state == 1 && e->at < to)
            rn_start(e, out);
        else if (e->state == 4 && e->at < to) {         /* its key came up while it waited: for as long as the key was down, times LENGTH */
            const int64_t held = e->start;
            rn_start(e, out);
            e->state = 3, e->at = e->start + held * (e->mult > 1 ? e->mult : 1);
        }
        else if (e->state == 3 && e->at < to)
            rn_end(e, out);
    }
}
static void rn_reset(void *st) { memset(st, 0, sizeof(rn_st)); }
static int rn_view(const void *st, uint8_t *o)          /* the notes it is sounding: how far each is from its key, and its velocity */
{
    const rn_st *r = st;
    int i, n = 0;
    for (i = 0; i < RNN && n < 15; i++)
        if (r->e[i].state == 2)
            o[1 + 2 * n] = (uint8_t)(int8_t)(r->e[i].p - r->e[i].key), o[2 + 2 * n] = r->e[i].vel, n++;
    o[0] = (uint8_t)n;
    return 1;
}

/* SELECT: each note goes through one of the next COUNT devices, then on past them all (OMX-27's selector). MODE: which
 * one, by chance or in turn up or down. Its end follows it into the same one (the zone keeps where each went) */
typedef struct { int at, last; } sel_st;
static void se_note(void *st, const float *v, const fd_znote *in, fd_zout *out)
{
    sel_st *m = st;
    const int s = z_slot(out), mode = (int)lroundf(v[0]);
    int c = (int)lroundf(v[1]), lane;
    if (!in->vel)
        return;
    c = c > FD_NMFX - 1 - s ? FD_NMFX - 1 - s : c;
    if (c < 1) {                                        /* nothing after it: on, as it came */
        z_put(out, in);
        return;
    }
    if (!roll(v[2])) {                                  /* a note that fails goes past all its lanes, as it came */
        const uint8_t ja = out->jat, jt = out->jto;
        out->jat = (uint8_t)s, out->jto = (uint8_t)(s + 1 + c);
        z_put(out, in);
        out->jat = ja, out->jto = jt;
        return;
    }
    lane = mode == 0 ? (int)(rnd() % (uint32_t)c) : mode == 1 ? m->at % c : (c - m->at % c) % c;      /* UP: 1, 2 .. ; DOWN: 1, c, c-1 .. */
    m->at = (m->at % c + 1) % c, m->last = lane + 1;     /* (counted within its lanes: every lane in turn whatever COUNT is) */
    out->lane = (int8_t)lane, out->jto = (uint8_t)(s + 1 + c);
    z_put(out, in);
    out->lane = -1;
}
static void se_reset(void *st) { ((sel_st *)st)->at = ((sel_st *)st)->last = 0; }
static int se_view(const void *st, uint8_t *o) { o[0] = (uint8_t)((const sel_st *)st)->last; return 1; }       /* the lane just taken, 1 the first; 0 none yet */

/* ================================================================== devices group 5 (docs/DEVICES-PLAN.md 2.4, 2.7, 2.8):
 * CHORALROOT, RAKE and GRIII, which play notes of their own. What each plays by itself is kept in a list with its end,
 * and what it means to play later in a queue; both run on the zone's clock (z_tick) */
#define PVN 40                          /* (a strum of seven notes over four octaves is 28, and its bass; review G, 153) */
#define PQN 40
typedef struct { uint8_t p, held; int64_t end; } pv_ent;      /* held: it ends when its key goes up, not by time */
typedef struct { pv_ent e[PVN]; int n; } pv_list;
typedef struct { uint8_t p, vel; int32_t len; int64_t at; } pq_ent;   /* len < 0: held */
typedef struct { pq_ent e[PQN]; int n; } pq_list;
static float tps_now(void) { return (P.bpm < 20 ? 120 : P.bpm) / 60.0f * 4.0f * FD_STEP; }     /* the clock's ticks a second */
static void pv_off(pv_list *l, int i, fd_zout *out)
{
    fd_znote n;
    const uint8_t was = out->in;
    memset(&n, 0, sizeof n);
    n.pitch = l->e[i].p, n.clip = -1, n.tick = Q.tick, n.from = (uint8_t)(ZF_SLOT + z_slot(out));
    l->e[i] = l->e[--l->n];
    out->in = ZIN_SELF;
    z_put(out, &n);
    out->in = was;
}
static void pv_on(pv_list *l, int p, int vel, int64_t len, int held, fd_zout *out)
{
    fd_znote n;
    const uint8_t was = out->in;
    int i;
    if (p < 0 || p > 127)
        return;
    for (i = 0; i < l->n; i++)
        if (l->e[i].p == p) {                           /* the same note again: struck anew, and still held if it was (a BASS an ARP's step lands on: second reader, 145) */
            held |= l->e[i].held;
            pv_off(l, i, out);
            break;
        }
    if (l->n >= PVN)
        pv_off(l, 0, out);
    memset(&n, 0, sizeof n);
    n.pitch = (uint8_t)p, n.vel = (uint8_t)(vel < 1 ? 1 : vel > 127 ? 127 : vel), n.clip = -1, n.tick = Q.tick, n.len = (int32_t)(len > 0 ? len : 0);
    n.from = (uint8_t)(ZF_SLOT + z_slot(out));
    l->e[l->n].p = (uint8_t)p, l->e[l->n].held = (uint8_t)held, l->e[l->n].end = Q.tick + (len < 1 ? 1 : len), l->n++;
    out->in = ZIN_SELF;
    z_put(out, &n);
    out->in = was;
}
static void pv_tick(pv_list *l, int64_t to, fd_zout *out)
{
    int i;
    for (i = 0; i < l->n; i++)
        if (!l->e[i].held && l->e[i].end < to)
            pv_off(l, i--, out);
}
static void pv_held(pv_list *l, fd_zout *out)
{
    int i;
    for (i = 0; i < l->n; i++)
        if (l->e[i].held)
            pv_off(l, i--, out);
}
static void pv_all(pv_list *l, fd_zout *out)
{
    while (l->n)
        pv_off(l, l->n - 1, out);
}
static void pq_add(pq_list *q, int p, int vel, int64_t at, int64_t len)
{
    int i;
    if (p < 0 || p > 127)
        return;
    for (i = 0; i < q->n; i++)                          /* two of one pitch at one time are one, the louder */
        if (q->e[i].p == p && q->e[i].at == at) {
            if (vel > q->e[i].vel)
                q->e[i].vel = (uint8_t)vel;
            return;
        }
    if (q->n >= PQN)
        return;
    q->e[q->n].p = (uint8_t)p, q->e[q->n].vel = (uint8_t)(vel < 1 ? 1 : vel > 127 ? 127 : vel), q->e[q->n].at = at;
    q->e[q->n].len = len > INT32_MAX ? INT32_MAX : (int32_t)len, q->n++;
}
static void pq_run(pq_list *q, pv_list *l, int64_t to, fd_zout *out)
{
    int i;
    for (i = 0; i < q->n; i++)
        if (q->e[i].at < to) {
            const pq_ent e = q->e[i];
            q->e[i--] = q->e[--q->n];
            pv_on(l, e.p, e.vel, e.len < 0 ? 0 : e.len, e.len < 0, out);
        }
}
static int cmp_int(const void *a, const void *b) { return *(const int *)a - *(const int *)b; }
void z_chord_name(int keys, int root, int kind, char *out, int cap)
{
    static const char *const L[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    static const char *const Q[7] = { "DIM", "MIN", "MAJ", "SUS", "5", "AUG", "MIN4" };
    const int ex = kind >= 0 ? keys >> 4 & 15 : 0;      /* MAJ is left off under an extension; the minor seventh is 7, the major MAJ7 (review G, 153) */
    snprintf(out, (size_t)cap, "%s%s%s%s%s%s", L[(root % 12 + 12) % 12], kind < 0 || kind > 6 || (kind == 2 && ex) ? "" : Q[kind], ex & 1 ? "6" : "",
             ex & 2 ? "7" : "", ex & 4 ? "MAJ7" : "", ex & 8 ? "9" : "");
}

/* ------------------------------------------------------------------ CHORALROOT (2.4): a note in is a root; the chord keys
 * down (its data) say what chord is built on it. Types: DIM, MIN, MAJ, SUS; extensions 6, M7 (the minor seventh), MAJ7,
 * 9, which stack. SECRET lets two types make a power chord, an augmented one or a minor fourth chord. KEY snaps roots
 * to its scale, and plays the chord that belongs on a root with no key down. PERFORM plays the chord's notes in time.
 * One chord sounds at a time: a new root ends the one before */
enum { CR_LOCK, CR_VOICE, CR_BASS, CR_KEY, CR_MIN, CR_STYLE, CR_EXT, CR_6TH, CR_SECRET, CR_PERF, CR_RATE, CR_DIV, CR_ORDER, CR_RANGE, CR_GATE, CR_CHANCE };
enum { CB_KEYS, CB_LAST, CB_AMOUNT, CB_SWING, CB_PAT, CB_ROT, CB_HOLD, CB_RETRIG, CB_BANK, CB_PADS = 16 };
enum { CP_OFF, CP_STRUM, CP_SLOP, CP_ARP, CP_PATTERN, CP_HARP };
static const int8_t CR_TYPE[7][4] = { { 0, 3, 6, -1 }, { 0, 3, 7, -1 }, { 0, 4, 7, -1 }, { 0, 5, 7, -1 }, { 0, 7, 12, -1 }, { 0, 4, 8, -1 }, { 0, 3, 5, 7 } };
static const int8_t CR_MAJS[7] = { 0, 2, 4, 5, 7, 9, 11 }, CR_MINS[7] = { 0, 2, 3, 5, 7, 8, 10 };
static const int8_t CR_PAT[12][8] = {                   /* PATTERN's twelve, as places in the chord walked up its range; -1 a rest, -2 the end */
    { 0, 1, 2, 3, -2 }, { 0, 2, 1, 3, -2 }, { 0, 1, 2, 1, -2 }, { 0, -1, 1, 2, -2 }, { 0, 0, 1, 2, -2 }, { 0, 2, 3, 2, 1, 2, -2 },
    { 3, 2, 1, 0, -2 }, { 0, 1, 0, 2, 0, 3, -2 }, { 0, 2, 1, 2, -2 }, { 0, -1, 2, -1, 1, 3, -2 }, { 0, 3, 1, 2, -2 }, { 0, 1, 2, 3, 2, 1, -2 } };
static int64_t cr_div(int d)
{
    static const int den[12] = { 1, 2, 4, 6, 8, 12, 16, 24, 32, 48, 64, 96 };     /* in halves of a whole note: 2/1 is one */
    d = d < 0 ? 0 : d > 11 ? 11 : d;
    return (int64_t)ARP_WHOLE * 2 / den[d];
}
typedef struct {
    pv_list pv;
    pq_list pq;
    int root, vel, last, keys, seen, free, broot;       /* the root sounding (-1 none), the last root, the keys as last seen; free: FREE's chord on the last root; broot: the root the chord was built on (KEY snaps it) */
    uint8_t held[16];
    int nheld;
    int nt[12], n, bass, kind;                          /* the chord sounding, low to high; its type (0 DIM .. 6 minor fourth, -1 a single note) */
    int on, pos, dir;                                   /* ARP and PATTERN: walking, where, which way */
    int64_t next, fend;                                 /* fend: when a FREE chord struck with LOCK on ends (0: when its key goes up) */
    int seq[48], nseq;
} cr_st;
_Static_assert(sizeof(cr_st) <= FD_ZST, "a choral root's state fits its room");
/* the chord on root from the keys down: nt low to high, how many; bass: the root again low, or -1 */
static int cr_build(const float *v, const int16_t *b, int root, int *nt, int *bass, int *kind, int *rootp)
{
    const int keys = b[CB_KEYS] & 255, types = keys & 15, ext = keys >> 4 & 15, key = (int)lroundf(v[CR_KEY]), minor = (int)lroundf(v[CR_MIN]) == 1;
    const int8_t *sc = minor ? CR_MINS : CR_MAJS;
    int n = 0, i, ty = -1, deg = 0;
    *bass = -1, *kind = -1;
    if (key > 0) {                                      /* the root onto the scale: down to the nearest of its notes */
        const int pc = ((root - (key - 1)) % 12 + 12) % 12;
        for (i = 6; i > 0 && sc[i] > pc; i--)
            ;
        deg = i, root -= pc - sc[i];
        if (root < 0)                                   /* (snapped down past the bottom: the scale's note an octave up) */
            root += 12;
    }
    *rootp = root;
    if (types) {
        const int cnt = __builtin_popcount((unsigned)types), sec = (int)lroundf(v[CR_SECRET]), simple = (int)lroundf(v[CR_STYLE]) == 0;
        if (cnt == 2 && (types & 8) && (sec == 2 || (sec == 1 && simple)))
            ty = types & 1 ? 4 : types & 4 ? 5 : 6;      /* DIM + SUS a power chord, MAJ + SUS augmented, MIN + SUS a minor fourth chord */
        if (ty < 0)                                     /* two types: the last pressed counts */
            ty = cnt > 1 && b[CB_LAST] >= 0 && b[CB_LAST] < 4 && (types >> b[CB_LAST] & 1) ? b[CB_LAST] : __builtin_ctz((unsigned)types);
        for (i = 0; i < 4 && CR_TYPE[ty][i] >= 0; i++)
            nt[n++] = root + CR_TYPE[ty][i];
    } else if (key > 0) {                               /* KEY and no type: the chord that belongs on the root, thirds in the scale */
        for (i = 0; i < 3; i++) {
            const int d = deg + 2 * i;
            nt[n++] = root + sc[d % 7] + 12 * (d / 7) - sc[deg];
        }
        ty = nt[1] - root == 3 ? (nt[2] - root == 6 ? 0 : 1) : 2;
    } else if (ext) {
        for (i = 0; i < 3; i++)
            nt[n++] = root + CR_TYPE[2][i];
        ty = 2;
    } else {
        nt[0] = root;
        return 1;
    }
    *kind = ty;
    if (ext & 1)
        nt[n++] = root + ((ext & 6) && (int)lroundf(v[CR_6TH]) == 1 ? 21 : 9);
    if (ext & 2)
        nt[n++] = root + 10;
    if (ext & 4)
        nt[n++] = root + 11;
    if (ext & 8)
        nt[n++] = root + 14;
    qsort(nt, (size_t)n, sizeof *nt, cmp_int);
    {                                                   /* VOICING: the lowest up an octave a step, or the highest down; not past 0 or 127 (review G) */
        const int vo = (int)lroundf(v[CR_VOICE]);
        for (i = 0; i < (vo < 0 ? -vo : vo); i++) {
            if (vo > 0 && nt[0] + 12 <= 127)
                nt[0] += 12;
            else if (vo < 0 && nt[n - 1] - 12 >= 0)
                nt[n - 1] -= 12;
            else
                break;
            qsort(nt, (size_t)n, sizeof *nt, cmp_int);
        }
    }
    {                                                   /* notes past 127 are not the chord (they would not sound, and the picture would wrap them) */
        int m = 0;
        for (i = 0; i < n; i++)
            if (nt[i] >= 0 && nt[i] <= 127)
                nt[m++] = nt[i];
        n = m;
    }
    {
        const int bs = (int)lroundf(v[CR_BASS]);        /* 0 OCT: the root an octave under, its home; the others from there (2.4) */
        if (bs > 0 && root - 12 + 12 * (bs - 3) >= 0 && root - 12 + 12 * (bs - 3) <= 127)
            *bass = root - 12 + 12 * (bs - 3);
    }
    return n;
}
/* the order its notes are played in, over RANGE octaves: into seq */
static int cr_order(const cr_st *c, int order, int range, int *seq)
{
    int base[48], m = 0, i, r, n = 0;
    range = range < 1 ? 1 : range > 4 ? 4 : range;
    for (r = 0; r < range; r++)
        for (i = 0; i < c->n && m < 48; i++)
            base[m++] = c->nt[i] + 12 * r;
    if (!m)
        return 0;
    switch (order) {
    case 1: for (i = m - 1; i >= 0; i--) seq[n++] = base[i]; break;
    case 2: for (i = 0; i < m; i++) seq[n++] = base[i]; for (i = m - 2; i > 0 && n < 48; i--) seq[n++] = base[i]; break;
    case 3: for (i = m - 1; i >= 0; i--) seq[n++] = base[i]; for (i = 1; i < m - 1 && n < 48; i++) seq[n++] = base[i]; break;
    default: for (i = 0; i < m; i++) seq[n++] = base[i]; break;      /* UP; PLAYED, the chord as built; RANDOM draws as it goes */
    }
    return n;
}
static void cr_stop(cr_st *c, fd_zout *out)
{
    pv_all(&c->pv, out);
    c->pq.n = 0, c->on = 0, c->n = 0, c->free = 0;
}
static void cr_start(cr_st *c, const float *v, const int16_t *b, int root, int vel, fd_zout *out)
{
    const int perf = (int)lroundf(v[CR_PERF]), range = (int)lroundf(v[CR_RANGE]), order = (int)lroundf(v[CR_ORDER]);
    const float tps = tps_now(), gate = (10.0f + v[CR_GATE] * 110.0f) / 100.0f;
    const float rate_ms = 5.0f * powf(100.0f, v[CR_RATE]);
    const int64_t step = (int64_t)(rate_ms * tps / 1000.0f) < 1 ? 1 : (int64_t)(rate_ms * tps / 1000.0f);
    const int strum = perf == CP_STRUM || perf == CP_SLOP || perf == CP_HARP, updown = order == 2 || order == 3;
    int i;
    const int keep_arp = c->on && !(b[CB_RETRIG] & 1);
    pv_all(&c->pv, out);
    out->of = (uint8_t)(root >= 0 && root < 128 ? root + 1 : 0);        /* (its root's bend and pressure are the whole chord's: 807) */
    c->pq.n = 0;
    c->n = cr_build(v, b, root, c->nt, &c->bass, &c->kind, &c->broot), c->vel = vel, c->free = 0;
    if (c->bass >= 0)
        pv_on(&c->pv, c->bass, vel, 0, 1, out);
    if (perf == CP_OFF || c->kind < 0) {                /* all at once, held while the root is */
        c->on = 0;
        for (i = 0; i < c->n; i++)
            pv_on(&c->pv, c->nt[i], vel, 0, 1, out);
        return;
    }
    c->nseq = cr_order(c, strum && updown ? 0 : order, range, c->seq);     /* a strum's UP DOWN is one way, then the other: not both in one (second reader, 145) */
    if (order == 5)                                     /* RANDOM: shuffled once */
        for (i = c->nseq - 1; i > 0; i--) {
            const int j = (int)(rnd() % (uint32_t)(i + 1)), t = c->seq[i];
            c->seq[i] = c->seq[j], c->seq[j] = t;
        }
    if (strum) {
        const float amt = (float)b[CB_AMOUNT] / 100.0f;
        const int64_t hl = (int64_t)((float)step * (float)c->nseq * gate) < 1 ? 1 : (int64_t)((float)step * (float)c->nseq * gate);
        int64_t at = Q.tick;
        c->on = 0;
        if (updown)                                     /* UP DOWN: each strum the other way, the first up; DOWN UP, the first down */
            c->dir ^= 1;
        for (i = 0; i < c->nseq; i++) {
            const int k = updown && (order == 2 ? !c->dir : c->dir) ? c->nseq - 1 - i : i;
            int vv = vel;
            if (perf == CP_SLOP) {                      /* uneven: in time and in how hard; the first at once, as STRUM's (review G) */
                const float j = rfl();
                if (i)
                    at += (int64_t)((float)step * (1.0f + amt * (j * 2.0f - 1.0f)));
                vv = (int)((float)vel * (1.0f - amt * 0.4f * rfl()));
            } else if (i)
                at += step;
            pq_add(&c->pq, c->seq[k], vv, i || perf == CP_SLOP ? at : Q.tick, perf == CP_HARP ? hl : -1);
        }
        return;
    }
    if (!keep_arp)                                      /* ARP and PATTERN: from the first, on the grid of DIV */
        c->pos = 0;
    if (!c->on) {
        const int64_t d = cr_div((int)lroundf(v[CR_DIV])), g0 = q_grid0();
        c->next = Q.playing ? g0 + (Q.tick - g0 + d - 1) / d * d : Q.tick;
    }
    c->on = 1;
}
static void cr_note(void *st, const float *v, const fd_znote *in, fd_zout *out)
{
    cr_st *c = st;
    const int16_t *b = P.t[z_track(out)].mblob[z_slot(out)];
    int i;
    if (!in->vel) {
        if (last_one(out, c->held, c->nheld, in->pitch))
            return;
        for (i = 0; i < c->nheld; i++)
            if (c->held[i] == in->pitch) {
                memmove(c->held + i, c->held + i + 1, (size_t)(c->nheld - i - 1)), c->nheld--;
                break;
            }
        if (in->pitch != c->root || memchr(c->held, in->pitch, (size_t)c->nheld))      /* (it is down by another yet) */
            return;
        if (c->nheld) {                                 /* another root still down: its chord */
            c->root = c->held[c->nheld - 1];
            cr_start(c, v, b, c->root, c->vel, out);
            return;
        }
        c->root = -1;
        pv_held(&c->pv, out);                           /* what was to come of a strum is not played */
        c->pq.n = 0;
        if (!(c->on && (b[CB_HOLD] & 1) && (int)lroundf(v[CR_PERF]) == CP_ARP))
            c->on = 0, c->n = 0;
        return;
    }
    if (!roll(v[CR_CHANCE])) {                          /* a note that fails goes through as a single note */
        z_put(out, in);
        return;
    }
    if (c->nheld < 16)
        c->held[c->nheld++] = in->pitch;
    c->root = c->last = in->pitch;
    cr_start(c, v, b, in->pitch, in->vel, out);
}
static void cr_tick(void *st, const float *v, int64_t from, int64_t to, fd_zout *out)
{
    cr_st *c = st;
    const int16_t *b = P.t[z_track(out)].mblob[z_slot(out)];
    const int keys = b[CB_KEYS] & 255;
    (void)from;
    out->of = (uint8_t)(c->root >= 0 ? c->root + 1 : c->last >= 0 ? c->last + 1 : 0);
    if (!c->seen)
        c->seen = 1, c->keys = keys;
    if (keys != c->keys) {                              /* a chord key went down or up */
        const int was = c->keys, style = (int)lroundf(v[CR_STYLE]);
        const int gained = keys >> 4 & ~(was >> 4) & 15, ext_only = (keys & 15) == (was & 15) && gained && !((was >> 4) & ~(keys >> 4) & 15);
        c->keys = keys;
        if (c->root >= 0) {
            if (ext_only && (int)lroundf(v[CR_EXT]) == 0 && (int)lroundf(v[CR_PERF]) == CP_OFF) {     /* ADD NOTE: only what was added */
                int nt[12], bass, kind, br, n = cr_build(v, b, c->root, nt, &bass, &kind, &br), i, j;
                for (i = 0; i < c->n; i++) {            /* a note the new chord no longer has ends (6TH OCTAVE UP moves the sixth; review G) */
                    for (j = 0; j < n && nt[j] != c->nt[i]; j++)
                        ;
                    if (j == n)
                        for (j = 0; j < c->pv.n; j++)
                            if (c->pv.e[j].p == c->nt[i] && c->pv.e[j].held && c->nt[i] != c->bass) {
                                pv_off(&c->pv, j, out);
                                break;
                            }
                }
                for (i = 0; i < n; i++) {
                    for (j = 0; j < c->n && c->nt[j] != nt[i]; j++)
                        ;
                    if (j == c->n)
                        pv_on(&c->pv, nt[i], c->vel, 0, 1, out);
                }
                memcpy(c->nt, nt, sizeof nt), c->n = n, c->kind = kind;
            } else if (style > 0 || ext_only)           /* ADVANCED and FREE replay the chord; PLAY CHORD strikes it whole */
                cr_start(c, v, b, c->root, c->vel, out);
        } else if (style == 2 && keys && (keys & ~was) && c->last >= 0) {     /* FREE: a key alone sounds the last root's chord */
            cr_start(c, v, b, c->last, c->vel > 0 ? c->vel : 100, out);
            c->free = 1;
            c->fend = v[CR_LOCK] >= 0.5f ? Q.tick + 4 * FD_STEP : 0;          /* LOCK: a click has no letting go, so it sounds a beat (review G) */
        } else if (c->free && (!keys || (was & ~keys)))                           /* a key let go ends it */
            cr_stop(c, out);
    }
    if (c->free && c->root < 0 && ((c->fend && Q.tick >= c->fend) || (int)lroundf(v[CR_STYLE]) != 2))
        cr_stop(c, out);                                /* its beat is over, or STYLE is no longer FREE */
    if (c->on && c->root < 0 && !c->free && !((b[CB_HOLD] & 1) && (int)lroundf(v[CR_PERF]) == CP_ARP))
        c->on = 0, c->n = 0;                            /* HOLD let go with no root down: the arp ends (second reader, 145) */
    if (c->on && c->nseq) {                             /* ARP and PATTERN */
        const int perf = (int)lroundf(v[CR_PERF]);
        const int64_t d = cr_div((int)lroundf(v[CR_DIV]));
        const float gate = (10.0f + v[CR_GATE] * 110.0f) / 100.0f, sw = (float)(b[CB_SWING] < 50 ? 50 : b[CB_SWING] > 75 ? 75 : b[CB_SWING]) / 100.0f - 0.5f;
        int guard = 8;
        if (perf != CP_ARP && perf != CP_PATTERN)
            c->on = 0;
        while (c->on && c->next < to && guard--) {
            int p = -1;
            if (perf == CP_ARP)
                p = (int)lroundf(v[CR_ORDER]) == 5 ? c->seq[rnd() % (uint32_t)c->nseq] : c->seq[c->pos % c->nseq];
            else {
                const int8_t *pt = CR_PAT[(b[CB_PAT] < 1 ? 1 : b[CB_PAT] > 12 ? 12 : b[CB_PAT]) - 1];
                int len = 0, k;
                while (len < 8 && pt[len] != -2)
                    len++;
                k = pt[((c->pos + b[CB_ROT]) % len + len) % len];
                p = k < 0 ? -1 : c->seq[k % c->nseq];
            }
            if (p >= 0)
                pv_on(&c->pv, p, c->vel, (int64_t)((float)d * gate), 0, out);
            c->pos++;
            c->next += d + ((c->pos & 1) ? (int64_t)((float)d * sw * 2.0f) : -(int64_t)((float)d * sw * 2.0f));
        }
    }
    pq_run(&c->pq, &c->pv, to, out);
    pv_tick(&c->pv, to, out);
}
static void cr_reset(void *st)
{
    cr_st *c = st;
    memset(c, 0, sizeof *c);
    c->root = c->last = -1, c->bass = -1, c->kind = -1;
}
static int cr_view(const void *st, uint8_t *o)          /* 0 how many, 1.. the chord's notes (ten at most), 11 the root it is built on, 12 its type +1, 13 the bass +1, 14 the step walked +1 */
{
    const cr_st *c = st;
    int i;
    o[0] = (uint8_t)(c->n > 10 ? 10 : c->n);
    for (i = 0; i < o[0]; i++)
        o[1 + i] = (uint8_t)c->nt[i];
    o[11] = (uint8_t)(c->n ? c->broot : c->last >= 0 ? c->last : 0), o[12] = (uint8_t)(c->kind + 1), o[13] = (uint8_t)(c->bass + 1);
    o[14] = (uint8_t)(c->on ? c->pos % 255 + 1 : 0);
    return 1;
}

/* ------------------------------------------------------------------ RAKE (2.7): the held chord's notes round a ring, in
 * STYLE's order and again up each octave of RANGE; a pick with momentum goes round, and each note it crosses sounds,
 * as hard as it goes. The hand pushes it (its data: a push's count and how much, a stop's count, whether a push sets the
 * speed), FRICTION slows it,
 * its LFO swings it. WALL turns it back at the top; CHIMES and WIND hang each note as a pendulum by its pitch, and
 * two that meet both sound */
enum { RK_ENG, RK_STYLE, RK_RANGE, RK_FRICT, RK_GATE, RK_LATCH, RK_SHAPE, RK_LRATE, RK_LDEPTH, RK_QUANT, RK_AMT, RK_CHANCE };
enum { RB_PUSH, RB_AMOUNT, RB_STOP, RB_SET };          /* RB_SET: a push sets the speed (a drag in the page) rather than adding to it (a turn of the wheel) */
enum { RE_STRUM, RE_WALL, RE_CHIMES, RE_WIND };
#define RKM 32
typedef struct {
    pv_list pv;
    pq_list pq;
    uint8_t held[16], chord[16];
    int nheld, nchord, nm, seen, push, stop;
    uint8_t mk[RKM][4], mkn[RKM];                        /* the markers: up to four notes each (CHORD: the chord at one place) */
    float pos, speed, lph, prev, poff;                  /* the pick's place (0 to 1 round), turns a second; the LFO's phase; the place last seen, the LFO's last offset */
    float px[RKM], pw[RKM], cool[RKM];                  /* the pendulums: how far each hangs out, how fast, how long until it may sound again */
    int bstyle, brange, latched;                        /* the STYLE and RANGE the ring was built with, LATCH as last seen (-1: not yet) */
    int64_t qcell, qat;                                 /* QUANTIZE: the cell a note last went to, and when that note plays; */
    int qv, qset;                                       /* how hard it is, whether there is one */
} rk_st;
_Static_assert(sizeof(rk_st) <= FD_ZST, "a rake's state fits its room");
static void rk_build(rk_st *r, int style, int range)
{
    int base[48], m = 0, i, j, k, n = 0, seq[64];
    r->bstyle = style, r->brange = range;
    range = range < 1 ? 1 : range > 4 ? 4 : range;
    r->nm = 0;
    if (!r->nchord)
        return;
    if (style == 13) {                                  /* CHORD: the chord at one place, an octave a place (every note of it sounds, rk_sound;
                                                         * these four are what the picture shows); an octave with no note under 128 is no place */
        for (k = 0; k < range && r->nm < RKM; k++) {
            r->mkn[r->nm] = 0;
            for (i = 0; i < r->nchord && r->mkn[r->nm] < 4; i++)
                if (r->chord[i] + 12 * k <= 127)
                    r->mk[r->nm][r->mkn[r->nm]++] = (uint8_t)(r->chord[i] + 12 * k);
            if (r->mkn[r->nm])
                r->nm++;
        }
        return;
    }
    for (k = 0; k < range; k++)
        for (i = 0; i < r->nchord && m < 48; i++)
            base[m++] = r->chord[i] + 12 * k;
    switch (style) {
    case 1: for (i = m - 1; i >= 0; i--) seq[n++] = base[i]; break;
    case 2: for (i = 0; i < m; i++) seq[n++] = base[i]; for (i = m - 2; i > 0 && n < 64; i--) seq[n++] = base[i]; break;
    case 3: for (i = m - 1; i >= 0; i--) seq[n++] = base[i]; for (i = 1; i < m - 1 && n < 64; i++) seq[n++] = base[i]; break;
    case 4: for (i = 0; i < m && n < 64; i++) seq[n++] = base[i]; for (i = m - 1; i >= 0 && n < 64; i--) seq[n++] = base[i]; break;
    case 5: for (i = m - 1; i >= 0 && n < 64; i--) seq[n++] = base[i]; for (i = 0; i < m && n < 64; i++) seq[n++] = base[i]; break;
    case 6: case 7: case 8:                             /* CONVERGE: the ends inward; DIVERGE: the middle outward */
        for (i = 0, j = m - 1; i <= j; i++, j--) {
            seq[n++] = base[i];
            if (i != j)
                seq[n++] = base[j];
        }
        if (style == 7)
            for (i = 0, j = n - 1; i < j; i++, j--)
                k = seq[i], seq[i] = seq[j], seq[j] = k;
        if (style == 8)                                 /* CON & DIV: inward, then back out, as the arp's (review G) */
            for (i = n - 2; i > 0 && n < 64; i--)
                seq[n++] = seq[i];
        break;
    case 9: case 10:                                    /* PINKY: the top, then each note from the top down; and back, as the arp's HI-UP (review G) */
        for (i = m - 2; i >= 0 && n < 62; i--)
            seq[n++] = base[m - 1], seq[n++] = base[i];
        if (style == 10)
            for (i = 1; i < m - 2 && n < 62; i++)
                seq[n++] = base[m - 1], seq[n++] = base[i];
        if (!n)
            seq[n++] = base[0];
        break;
    case 11: case 12:                                   /* THUMB: the bottom, then each note */
        for (i = 1; i < m && n < 62; i++)
            seq[n++] = base[0], seq[n++] = base[i];
        if (style == 12)
            for (i = m - 2; i > 1 && n < 62; i--)
                seq[n++] = base[0], seq[n++] = base[i];
        if (!n)
            seq[n++] = base[0];
        break;
    case 14:                                            /* RANDOM: shuffled once */
        for (i = 0; i < m; i++)
            seq[n++] = base[i];
        for (i = n - 1; i > 0; i--)
            j = (int)(rnd() % (uint32_t)(i + 1)), k = seq[i], seq[i] = seq[j], seq[j] = k;
        break;
    default: for (i = 0; i < m; i++) seq[n++] = base[i]; break;
    }
    for (i = 0, j = 0; i < n && j < RKM; i++)          /* a note past 127 is no marker, not a 127 again (review G) */
        if (seq[i] <= 127)
            r->mk[j][0] = (uint8_t)seq[i], r->mkn[j++] = 1;
    r->nm = j;
}
static void rk_note(void *st, const float *v, const fd_znote *in, fd_zout *out)
{
    rk_st *r = st;
    const int latch = v[RK_LATCH] >= 0.5f;
    int i;
    if (!in->vel) {
        if (last_one(out, r->held, r->nheld, in->pitch))
            return;
        for (i = 0; i < r->nheld; i++)
            if (r->held[i] == in->pitch) {
                memmove(r->held + i, r->held + i + 1, (size_t)(r->nheld - i - 1)), r->nheld--;
                if (!latch && !memchr(r->held, in->pitch, (size_t)r->nheld)) {      /* not latched: the chord is what is still held */
                    int j, k;
                    for (j = 0; j < r->nchord; j++)
                        if (r->chord[j] == in->pitch) {
                            for (k = j; k < r->nchord - 1; k++)
                                r->chord[k] = r->chord[k + 1];
                            r->nchord--;
                            break;
                        }
                    rk_build(r, (int)lroundf(v[RK_STYLE]), (int)lroundf(v[RK_RANGE]));
                }
                break;
            }
        return;
    }
    if (!roll(v[RK_CHANCE])) {
        z_put(out, in);
        return;
    }
    if (r->nheld >= 16)                                 /* a seventeenth key: not taken, so its letting go leaves nothing behind (second reader, 145) */
        return;
    if (!r->nheld)                                      /* the first key of a new chord */
        r->nchord = 0;
    r->held[r->nheld++] = in->pitch;
    for (i = 0; i < r->nchord && r->chord[i] != in->pitch; i++)
        ;
    if (i == r->nchord && r->nchord < 16) {             /* into the chord, kept low to high */
        int j = r->nchord++;
        while (j > 0 && r->chord[j - 1] > in->pitch)
            r->chord[j] = r->chord[j - 1], j--;
        r->chord[j] = in->pitch;
    }
    rk_build(r, (int)lroundf(v[RK_STYLE]), (int)lroundf(v[RK_RANGE]));
}
static void rk_sound(rk_st *r, const float *v, int m, int vel)
{
    const float tps = tps_now(), gate_ms = 60.0f * powf(15.0f, v[RK_GATE]);
    const int64_t len = (int64_t)(gate_ms * tps / 1000.0f);
    const int q = (int)lroundf(v[RK_QUANT]);
    int i;
    int64_t at = Q.tick;
    if (q > 0) {                                        /* QUANTIZE: toward the next line of its grid, AMOUNT of the way */
        static const int cell[6] = { 0, FD_STEP / 2, FD_STEP, 2 * FD_STEP, 4 * FD_STEP, 16 * FD_STEP };
        const int64_t g0 = q_grid0(), c = cell[q > 5 ? 5 : q], target = g0 + (Q.tick - g0 + c - 1) / c * c;
        at = Q.tick + (int64_t)((float)(target - Q.tick) * v[RK_AMT]);
    }
    if (q > 0) {                                        /* notes in one cell become one, the loudest (2.7) */
        static const int cell[6] = { 0, FD_STEP / 2, FD_STEP, 2 * FD_STEP, 4 * FD_STEP, 16 * FD_STEP };
        const int64_t g0 = q_grid0(), c = cell[q > 5 ? 5 : q], target = g0 + (Q.tick - g0 + c - 1) / c * c;
        if (r->qset && r->qcell == target) {
            int had = 0;
            for (i = 0; i < r->pq.n; i++)
                had |= r->pq.e[i].at == r->qat;
            if (!had || vel <= r->qv)                   /* (the cell's note has played, or is louder) */
                return;
            for (i = 0; i < r->pq.n; i++)
                if (r->pq.e[i].at == r->qat)
                    r->pq.e[i--] = r->pq.e[--r->pq.n];
        }
        r->qset = 1, r->qcell = target, r->qat = at, r->qv = vel;
    }
    if ((int)lroundf(v[RK_STYLE]) == 13) {              /* CHORD: every note of the chord at this octave, not four (review G) */
        for (i = 0; i < r->nchord; i++)
            if (r->chord[i] + 12 * m <= 127)
                pq_add(&r->pq, r->chord[i] + 12 * m, vel, at, len < 1 ? 1 : len);
        return;
    }
    for (i = 0; i < r->mkn[m]; i++)
        pq_add(&r->pq, r->mk[m][i], vel, at, len < 1 ? 1 : len);
}
static float rk_shape(int sh, float ph)
{
    switch (sh) {
    case 1: return ph < 0.5f ? 4.0f * ph - 1.0f : 3.0f - 4.0f * ph;
    case 2: case 4: return 2.0f * ph - 1.0f;
    case 3: case 5: return 1.0f - 2.0f * ph;
    case 6: return ph < 0.5f ? 1.0f : -1.0f;
    default: return sinf(6.2831853f * ph);
    }
}
/* a pendulum's own speed, by its note's pitch: 0.3 swings a second at the bottom to 3 at the top */
static float rk_w(int pitch)
{
    const float f = 0.3f + (float)(pitch > 36 ? pitch - 36 : 0) / 30.0f;
    return 6.2831853f * (f > 3 ? 3 : f);
}
#define RK_KNOCK 0.34f                  /* found by count: under it pendulums a hand's speed apart never meet; at it, WIND gives 9, 19 and 30 notes a second at 2, 4 and 8 turns a second */
#define RK_SPMAX 6.0f                   /* .. and no knock is harder than six turns a second's */
/* WIND (docs/mockups/midifx/NOTES.md 3): a pendulum sounds by itself each time it swings through its place of rest, as
 * hard as it swings: how far out, against its share of the ring. Under RK_WMIN of that it is silent, so WIND falls
 * quiet; from RK_WFULL it is as hard as can be. Its pick knocks RK_WKNOCK times as hard as CHIMES's, its pendulums
 * are damped RK_WDAMP (CHIMES's 1.5), and one sounds again no sooner than RK_WCOOL seconds. Found by count against the
 * five aims (docs/M0-AUDIT.md 181) */
#define RK_WMIN 0.13f
#define RK_WFULL 0.75f
#define RK_WKNOCK 1.4f
#define RK_WDAMP 3.5f
#define RK_WCOOL 0.3f
static void rk_tick(void *st, const float *v, int64_t from, int64_t to, fd_zout *out)
{
    rk_st *r = st;
    const int16_t *b = P.t[z_track(out)].mblob[z_slot(out)];
    const int eng = (int)lroundf(v[RK_ENG]), sh = (int)lroundf(v[RK_SHAPE]), nm = r->nm;
    const float tps = tps_now(), dt = (float)(to - from) / tps > 0.1f ? 0.1f : (float)(to - from) / tps;
    float np, delta, off = 0;
    int wrapped = 0, k;
    if (!r->seen)
        r->seen = 1, r->push = b[RB_PUSH], r->stop = b[RB_STOP], r->latched = -1;
    {
        const int latch = v[RK_LATCH] >= 0.5f, style = (int)lroundf(v[RK_STYLE]), range = (int)lroundf(v[RK_RANGE]);
        int rebuild = style != r->bstyle || range != r->brange; /* STYLE and RANGE change the ring at once, not at the next key (review G) */
        if (!latch && r->latched == 1) {               /* LATCH off: the chord is what is still held (none: the ring is empty) */
            int i, j;
            r->nchord = 0;
            for (i = 0; i < r->nheld; i++) {
                if (memchr(r->chord, r->held[i], (size_t)r->nchord))
                    continue;                           /* (a key down twice is in it once) */
                for (j = r->nchord; j > 0 && r->chord[j - 1] > r->held[i]; j--)
                    r->chord[j] = r->chord[j - 1];
                r->chord[j] = r->held[i], r->nchord++;
            }
            rebuild = 1;
        }
        r->latched = latch;
        if (rebuild)
            rk_build(r, style, range);
    }
    if (b[RB_STOP] != r->stop)                          /* stopped dead */
        r->stop = b[RB_STOP], r->speed = 0;
    if ((unsigned)((b[RB_PUSH] - r->push) & 0x7fff) - 1u < 0x3fffu) /* a push of the hand: its count gone on, round at 0x7fff (one gone back, by undo, is no push) */
        r->speed = (b[RB_SET] ? 0 : r->speed) + (float)b[RB_AMOUNT] / 1000.0f;
    r->push = b[RB_PUSH];
    if (dt <= 0)
        return;
    r->speed *= expf(-8.0f * v[RK_FRICT] * dt);         /* FRICTION: none turns for ever */
    if (fabsf(r->speed) < 0.002f)
        r->speed = 0;
    if (v[RK_LDEPTH] > 0.001f) {                        /* the LFO swings the pick, a quarter of the ring at the most */
        r->lph += 0.1f * powf(90.0f, v[RK_LRATE]) * dt;
        if (r->lph >= 1)
            r->lph -= floorf(r->lph), wrapped = 1;
        off = v[RK_LDEPTH] * 0.25f * rk_shape(sh, r->lph);
    }
    np = r->pos + r->speed * dt;
    if (eng == RE_WALL) {                               /* the wall: it turns back at the top, and loses some */
        if (np >= 1)
            np = 2.0f - np, r->speed = -r->speed * 0.7f;
        if (np < 0)
            np = -np, r->speed = -r->speed * 0.7f;
        np = np < 0 ? 0 : np > 0.9999f ? 0.9999f : np;
        delta = np - r->pos;
    } else
        delta = r->speed * dt, np -= floorf(np);
    delta += off - r->poff;
    r->pos = np, r->poff = off;
    if (nm > 0) {
        const float a = r->prev * (float)nm, z = (r->prev + delta) * (float)nm, sp = fabsf(delta) / dt;
        const int vel = (int)(22.0f + 88.0f * sp) < 20 ? 20 : (int)(22.0f + 88.0f * sp) > 127 ? 127 : (int)(22.0f + 88.0f * sp);
        if (wrapped && (sh == 4 || sh == 5)) {          /* a CHORD saw snapping back rakes every note */
            for (k = 0; k < nm; k++)
                rk_sound(r, v, k, vel);
        } else {
            const int lo = (int)floorf(a < z ? a : z), hi = (int)floorf(a < z ? z : a);
            int cnt = 0;
            for (k = lo + 1; k <= hi && cnt < nm; k++, cnt++) {      /* each marker the pick crossed, either way round */
                const int m = (k % nm + nm) % nm;
                if (eng != RE_WIND)
                    rk_sound(r, v, m, vel);
                if (eng >= RE_CHIMES)                   /* the pick knocks it: as far out as RK_KNOCK of its room for each turn a second, whatever its pitch (docs/M0-AUDIT.md 174) */
                    r->pw[m] += (delta > 0 ? RK_KNOCK : -RK_KNOCK) * (eng == RE_WIND ? RK_WKNOCK : 1.0f) * (sp > RK_SPMAX ? RK_SPMAX : sp) * rk_w(r->mk[m][0]) / (float)nm;
            }
        }
        if (eng >= RE_CHIMES) {                         /* the pendulums swing, each by its pitch; two that meet both sound */
            for (k = 0; k < nm; k++) {
                const float w = rk_w(r->mk[k][0]), was = r->px[k];
                r->pw[k] += (-w * w * r->px[k] - (eng == RE_WIND ? RK_WDAMP : 1.5f) * r->pw[k]) * dt;
                r->px[k] += r->pw[k] * dt;
                if (r->cool[k] > 0)
                    r->cool[k] -= dt;
                if (eng == RE_WIND && (was < 0) != (r->px[k] < 0) && r->cool[k] <= 0) {      /* through its place of rest: it sounds, as hard as it swings */
                    const float a = sqrtf(r->px[k] * r->px[k] + r->pw[k] * r->pw[k] / (w * w)) * (float)nm;
                    if (a >= RK_WMIN) {
                        const float f = (a - RK_WMIN) / (RK_WFULL - RK_WMIN);
                        rk_sound(r, v, k, (int)(20.0f + 107.0f * (f > 1 ? 1 : f)));
                        r->cool[k] = RK_WCOOL;
                    }
                }
            }
            for (k = 0; k < nm && nm > 1; k++) {
                const int j = (k + 1) % nm;
                const float gap = ((float)(k + 1) / (float)nm + r->px[j]) - ((float)k / (float)nm + r->px[k]);
                if (gap < 0.15f / (float)nm && r->cool[k] <= 0 && r->cool[j] <= 0) {
                    const float hit = fabsf(r->pw[k] - r->pw[j]) * (float)nm * 2.0f / (rk_w(r->mk[k][0]) + rk_w(r->mk[j][0])), t2 = r->pw[k];     /* how hard: by how far out they swing, not by their pitch */
                    const int hv = (int)(30.0f + 60.0f * hit) > 127 ? 127 : (int)(30.0f + 60.0f * hit);
                    rk_sound(r, v, k, hv), rk_sound(r, v, j, hv);
                    r->pw[k] = r->pw[j], r->pw[j] = t2, r->cool[k] = r->cool[j] = 0.12f;
                }
            }
        }
    }
    r->prev = r->prev + delta, r->prev -= floorf(r->prev);
    pq_run(&r->pq, &r->pv, to, out);
    pv_tick(&r->pv, to, out);
}
static void rk_reset(void *st)                          /* the transport's Stop: what it plays and its spin end; the keys held and the ring stay,
                                                         * as an arpeggiator keeps its held and latched notes (review G). Where it hears their ends: z_hush */
{
    rk_st *r = st, keep = *r;
    memset(r, 0, sizeof(rk_st));
    memcpy(r->held, keep.held, sizeof r->held), memcpy(r->chord, keep.chord, sizeof r->chord);
    memcpy(r->mk, keep.mk, sizeof r->mk), memcpy(r->mkn, keep.mkn, sizeof r->mkn);
    r->nheld = keep.nheld, r->nchord = keep.nchord, r->nm = keep.nm, r->bstyle = keep.bstyle, r->brange = keep.brange;
}
static void rk_forget(void *st, const float *v)         /* the keys held go up. LATCH keeps the ring, till the next key begins another */
{
    rk_st *r = st;
    r->nheld = 0;
    if (v[RK_LATCH] < 0.5f)
        r->nchord = r->nm = 0;
}
static int rk_view(const void *st, uint8_t *o)          /* 0 how many markers, 1 the pick's place (0 to 255 round), 2 how fast, 3 the pendulums' swing (0: none), 4.. each marker's first note (28 at most) */
{
    const rk_st *r = st;
    const float sp = fabsf(r->speed) * 64.0f;
    int i;
    o[0] = (uint8_t)r->nm, o[1] = (uint8_t)((int)(r->prev * 256.0f) & 255), o[2] = (uint8_t)(sp > 255 ? 255 : sp);
    o[3] = 0;
    for (i = 0; i < r->nm; i++)
        if (fabsf(r->px[i]) * 512.0f > o[3])
            o[3] = (uint8_t)(fabsf(r->px[i]) * 512.0f > 255 ? 255 : fabsf(r->px[i]) * 512.0f);
    for (i = 0; i < r->nm && i < 28; i++)
        o[4 + i] = r->mk[i][0];
    return 1;
}

/* ------------------------------------------------------------------ GRIII (2.8), its Euclid engine: four drum voices,
 * each a ring of LENGTH steps with DENSITY's share of them hit, spread evenly and turned by ROTATE, at RATE times the
 * sixteenths. It plays with the transport; notes that come in go through beside it. CHAOS lifts each voice's density by
 * a draw a bar; HUMANIZE moves velocity and time; SWING holds back every other step; FILL is half as dense again;
 * DROP fades the groups out in turn; SCENE slides toward a kept set */
enum { GR_D0, GR_CHAOS = 4, GR_HUMAN, GR_SWING, GR_FILL, GR_DROP, GR_SCENE, GR_MODE, GR_MAPX, GR_MAPY };
enum { GRM_MAPS, GRM_EUCLID };
enum { GB_RATE, GB_ROT, GB_LEN, GB_NOTE, GB_LAYER, GB_VMIN, GB_VMAX, GB_MUTE, GB_B = 32 };
static const float GR_MULT[9] = { 0.25f, 1.0f / 3.0f, 0.5f, 1, 2, 3, 4, 6, 8 };
typedef struct {
    pv_list pv;
    pq_list pq;
    int64_t bar, lastat[4], hitat[4];                   /* the tick of each voice's last step, and of its last stroke */
    int lift[4], dropped;
    uint32_t pat[4], acc[4];                            /* each voice's steps this bar, and (MAPS) its accents */
    uint8_t pos[4], len[4];
} gr_st;
/* MAPS (docs/DEVICES-PLAN.md 2.8 "How a step is decided", 11.15): the level of a map's part at a column, blended from
 * the four maps nearest X and Y in the 5 x 5 square (each 0..255 across it) */
static float gr_level(float mx, float my, int part, int col)
{
    const float fx = mx / 255.0f * 4.0f, fy = my / 255.0f * 4.0f;
    const int x0 = fx < 0 ? 0 : fx >= 4 ? 3 : (int)fx, y0 = fy < 0 ? 0 : fy >= 4 ? 3 : (int)fy;
    const float ax = fx - (float)x0, ay = fy - (float)y0;
    const int c = col & 31, p = part < 0 ? 0 : part > 2 ? 2 : part;
    const float a = GR_MAPS[y0 * 5 + x0][p][c], b = GR_MAPS[y0 * 5 + x0 + 1][p][c];
    const float d = GR_MAPS[(y0 + 1) * 5 + x0][p][c], e = GR_MAPS[(y0 + 1) * 5 + x0 + 1][p][c];
    return (a + (b - a) * ax) * (1 - ay) + (d + (e - d) * ax) * ay;
}
_Static_assert(sizeof(gr_st) <= FD_ZST, "GRIII's state fits its room");
static uint32_t gr_pattern(int hits, int len, int rot)
{
    uint32_t p = 0;
    int s;
    for (s = 0; s < len; s++)
        if (hits > 0 && (((s + rot) % len + len) % len * hits) % len < hits)
            p |= 1u << s;
    return p;
}
static void gr_note(void *st, const float *v, const fd_znote *in, fd_zout *out)
{
    (void)st, (void)v;
    z_put(out, in);                                     /* what comes in goes through beside it */
}
static float gr_scene(const float *v, const int16_t *b, float a, int at)
{
    return b[GB_B] && at >= 0 ? a + ((float)b[at] - a) * v[GR_SCENE] : a;
}
static void gr_tick(void *st, const float *v, int64_t from, int64_t to, fd_zout *out)
{
    gr_st *g = st;
    const int16_t *b = P.t[z_track(out)].mblob[z_slot(out)];
    int vc;
    int64_t g0, bar;
    if (!Q.playing) {                                   /* it plays with the transport; stopped, its rings are still shown as they would play */
        if (g->pv.n)
            pv_all(&g->pv, out);
        g->pq.n = 0, g->bar = -1;
        for (vc = 0; vc < 4; vc++) {                    /* (as they will play: SCENE slides them here too; review G) */
            const int16_t *vb = b + 8 * vc;
            const int len = (int)gr_scene(v, b, (float)(vb[GB_LEN] < 1 ? 1 : vb[GB_LEN] > 32 ? 32 : vb[GB_LEN]), GB_B + 6 + 3 * vc);
            const int L = len < 1 ? 1 : len > 32 ? 32 : len, rot = (int)gr_scene(v, b, (float)vb[GB_ROT], GB_B + 5 + 3 * vc);
            float dens = gr_scene(v, b, (float)(int)lroundf(v[GR_D0 + vc]), GB_B + 4 + 3 * vc) * (v[GR_FILL] >= 0.5f ? 1.5f : 1.0f);
            g->lastat[vc] = INT64_MIN, g->lift[vc] = 0, g->pos[vc] = 0;
            dens = dens > 255 ? 255 : dens;
            if ((int)lroundf(v[GR_MODE]) == GRM_MAPS) {  /* MAPS: the columns over the threshold, a bar's worth */
                const int cyc = 2 * (L > 16 ? 16 : L);
                const float mx = gr_scene(v, b, v[GR_MAPX], GB_B + 16), my = gr_scene(v, b, v[GR_MAPY], GB_B + 17), thr = 255.0f - dens;
                int c2;
                g->pat[vc] = 0, g->acc[vc] = 0;
                for (c2 = 0; c2 < cyc; c2++) {
                    const float lv = gr_level(mx, my, vb[GB_LAYER], (c2 + 2 * rot) & 31);
                    if (lv > thr) g->pat[vc] |= 1u << c2;
                    if (lv > thr && lv > 192) g->acc[vc] |= 1u << c2;
                }
                g->len[vc] = (uint8_t)cyc;
            } else
                g->pat[vc] = gr_pattern((int)lroundf(dens / 255.0f * (float)L), L, rot), g->len[vc] = (uint8_t)L, g->acc[vc] = 1u;
        }
        g->dropped = 0;
        return;
    }
    g0 = q_grid0();
    bar = (Q.tick - g0) / (16 * FD_STEP);
    if (bar != g->bar) {                                /* each bar: CHAOS drawn afresh, and what DROP leaves out */
        static const int order[4] = { 3, 1, 2, 0 };     /* percussion, snare, hats, kick */
        const int chaos = (int)gr_scene(v, b, (float)(int)lroundf(v[GR_CHAOS]), GB_B + 1), drop = (int)lroundf(v[GR_DROP]), stage = drop / 16;
        const float f = (float)(drop % 16) / 16.0f;
        int i;
        g->bar = bar, g->dropped = 0;
        for (vc = 0; vc < 4; vc++)
            g->lift[vc] = chaos > 0 ? (int)(rnd() % (uint32_t)(chaos + 1)) : 0;
        for (i = 0; i < 4; i++)
            if (i < stage || (i == stage && rfl() < f))
                g->dropped |= 1 << order[i];
        if (stage >= 5 || (stage == 4 && rfl() < f))
            g->dropped &= ~(1 << 2);                    /* the fifth stage fades the hats back in, as each stage fades a group (review G) */
    }
    for (vc = 0; vc < 4; vc++) {
        const int16_t *vb = b + 8 * vc;
        const int ri = vb[GB_RATE] < 0 ? 0 : vb[GB_RATE] > 8 ? 8 : vb[GB_RATE];
        const int len = (int)gr_scene(v, b, (float)(vb[GB_LEN] < 1 ? 1 : vb[GB_LEN] > 32 ? 32 : vb[GB_LEN]), GB_B + 6 + 3 * vc);
        const int rot = (int)gr_scene(v, b, (float)vb[GB_ROT], GB_B + 5 + 3 * vc);
        float dens = gr_scene(v, b, (float)(int)lroundf(v[GR_D0 + vc]), GB_B + 4 + 3 * vc);
        const int maps = (int)lroundf(v[GR_MODE]) == GRM_MAPS;
        /* EUCLID: a step a sixteenth at RATE 1/1. MAPS: a column a thirty-second, LENGTH and ROTATE in sixteenths (two
         * columns each), the map started again after LENGTH sixteenths, 16 or more the whole bar (11.15) */
        const int64_t step = (int64_t)((float)FD_STEP / GR_MULT[ri] / (maps ? 2.0f : 1.0f));
        int64_t k, k0 = (from - g0 + step - 1) / step;
        int hits, L = len < 1 ? 1 : len > 32 ? 32 : len;
        float thr = 0, mx = 0, my = 0;
        if (v[GR_FILL] >= 0.5f)
            dens *= 1.5f;
        if (!maps)
            dens += (float)g->lift[vc];
        dens = dens > 255 ? 255 : dens;
        if (maps) {                                     /* the ring: the steps that sound this bar (the bar's chaos in), and its accents */
            const int cyc = 2 * (L > 16 ? 16 : L), layer = vb[GB_LAYER];
            int c2;
            mx = gr_scene(v, b, v[GR_MAPX], GB_B + 16), my = gr_scene(v, b, v[GR_MAPY], GB_B + 17);      /* (SCENE slides the map too: 2.8) */
            thr = 255.0f - dens;
            g->pat[vc] = 0, g->acc[vc] = 0, g->len[vc] = (uint8_t)cyc;
            for (c2 = 0; c2 < cyc; c2++) {
                const float lv = gr_level(mx, my, layer, (c2 + 2 * rot) & 31) + (float)g->lift[vc];
                if (lv > thr) {
                    g->pat[vc] |= 1u << c2;
                    if (lv > 192)
                        g->acc[vc] |= 1u << c2;
                }
            }
            L = cyc;
        } else {
            hits = (int)lroundf(dens / 255.0f * (float)L);
            g->pat[vc] = gr_pattern(hits, L, rot), g->len[vc] = (uint8_t)L, g->acc[vc] = 1u;
        }
        if (k0 < 0)
            k0 = 0;
        if (g->lastat[vc] != INT64_MIN && g0 + k0 * step <= g->lastat[vc])     /* by time, not by count: a change of RATE keeps it going (second reader, 145) */
            k0 = (g->lastat[vc] - g0) / step + 1;
        for (k = k0; g0 + k * step < to; k++) {
            const int s = (int)(k % L);
            g->lastat[vc] = g0 + k * step, g->pos[vc] = (uint8_t)s;
            if (!(g->pat[vc] >> s & 1) || (g->dropped >> vc & 1) || vb[GB_MUTE])
                continue;
            {
                const float hum = gr_scene(v, b, v[GR_HUMAN] * 100.0f, GB_B + 2) / 100.0f, sw = gr_scene(v, b, v[GR_SWING] * 75.0f, GB_B + 3) / 100.0f;
                const int vmin = vb[GB_VMIN] < 1 ? 1 : vb[GB_VMIN] > 127 ? 127 : vb[GB_VMIN], vmax = vb[GB_VMAX] < vmin ? vmin : vb[GB_VMAX] > 127 ? 127 : vb[GB_VMAX];
                int vel = s == 0 ? vmax : vmin + (int)((float)(vmax - vmin) * 0.6f * rfl());      /* EUCLID: the downbeat is the accent */
                if (maps) {                             /* MAPS: VEL MIN at the threshold to VEL MAX at 255; an accent (over 192) at VEL MAX */
                    const float lv = gr_level(mx, my, vb[GB_LAYER], (s + 2 * rot) & 31) + (float)g->lift[vc];
                    vel = lv > 192 ? vmax : vmin + (int)lroundf((float)(vmax - vmin) * (thr >= 255 ? 1.0f : (lv - thr) / (255.0f - thr)));
                    vel = vel < vmin ? vmin : vel > vmax ? vmax : vel;
                }
                int64_t at = g0 + k * step;
                vel += (int)((rfl() * 2.0f - 1.0f) * hum * 30.0f);
                at += (int64_t)(rfl() * hum * 0.5f * (float)step);
                if (maps ? (k & 3) == 2 : (k & 1))       /* (SWING holds back every other sixteenth, in either engine) */
                    at += (int64_t)(sw * (float)(maps ? 2 * step : step));
                pq_add(&g->pq, vb[GB_NOTE] & 127, vel, at, step / 2 > FD_STEP / 4 ? step / 2 : FD_STEP / 4);
                g->hitat[vc] = at;
            }
        }
    }
    pq_run(&g->pq, &g->pv, to, out);
    pv_tick(&g->pv, to, out);
}
static void gr_reset(void *st)
{
    gr_st *g = st;
    int vc;
    memset(g, 0, sizeof *g);
    g->bar = -1;
    for (vc = 0; vc < 4; vc++)
        g->lastat[vc] = INT64_MIN, g->hitat[vc] = INT64_MIN;
}
static int gr_view(const void *st, uint8_t *o)          /* 0.. each voice's steps as 32 bits; 16 where each is; 20 each one's length; 24 the voices DROP leaves out; 25 which struck within the last step; 28.. each voice's accents as 32 bits */
{
    gr_st *g = (gr_st *)st;
    int vc;
    for (vc = 0; vc < 4; vc++) {
        memcpy(o + 4 * vc, &g->pat[vc], 4);
        o[16 + vc] = g->pos[vc], o[20 + vc] = g->len[vc];
    }
    o[24] = (uint8_t)g->dropped, o[25] = 0;
    for (vc = 0; vc < 4; vc++)
        memcpy(o + 28 + 4 * vc, &g->acc[vc], 4);
    for (vc = 0; vc < 4; vc++)                          /* struck within the last step: every reader sees it, none takes it away (second reader, 145) */
        if (g->hitat[vc] != INT64_MIN && Q.tick >= g->hitat[vc] && Q.tick < g->hitat[vc] + FD_STEP)
            o[25] |= (uint8_t)(1 << vc);
    return 1;
}

/* ------------------------------------------------------------------ HARMONOSCOPE (docs/HARMONOSCOPE.md): every note goes
 * through as it came; it keeps which notes make the chord, for its name (core/hscope.c names it). What sounds now is the
 * notes held, with the notes begun within HS_JOIN of the newest (an arpeggio named as it builds). The chord is the fullest
 * of that: it grows as notes are added and stays as they are let go, one by one; it ends when nothing sounds or when a
 * note comes that it does not hold while one it held has gone. An ended chord of two notes or more goes into the
 * history, newest first (so no half-built or half-released chord does). It is said once it has stood HS_SETTLE.
 * Shown: the chord, while any note sounds; with HOLD, until the next one */
enum { HV_FMT, HV_HOLD, HV_DO, HV_HIST, HV_CHANCE };
#define HS_JOIN 300
#define HS_SETTLE 250
#define HS_REC 16
#define HS_HIST 16
typedef struct {
    uint8_t held[128];                                  /* how many times each pitch is held */
    uint8_t rp[HS_REC]; uint32_t rms[HS_REC]; int nrec; /* the notes begun lately, newest last */
    uint32_t newest, changed;                           /* when the newest note began; when the chord last grew */
    uint8_t peak[12], npeak, ended, spoken, said;       /* the chord: its pitches, lowest first; it has ended; it has been said */
    uint8_t sounding;                                   /* how many pitches sound now */
    uint16_t hist[HS_HIST]; uint8_t nhist;              /* ended chords, newest first: the pitch classes (12 bits) and the bass's << 12 */
    uint8_t hold;
} hs_st;
static uint16_t hs_key(const uint8_t *p, int n)
{
    uint16_t m = 0;
    int i;
    for (i = 0; i < n; i++)
        m |= (uint16_t)(1u << (p[i] % 12));
    return n ? (uint16_t)(m | (p[0] % 12) << 12) : 0;
}
static int hs_within(const uint8_t *a, int na, const uint8_t *b, int nb)     /* every pitch of a is in b */
{
    int i, j;
    for (i = 0; i < na; i++) {
        for (j = 0; j < nb && b[j] != a[i]; j++)
            ;
        if (j == nb)
            return 0;
    }
    return 1;
}
static void hs_end(hs_st *h)                            /* the chord ends: into the history, unless it is the newest there */
{
    const uint16_t key = hs_key(h->peak, h->npeak);
    if (h->ended)
        return;
    h->ended = 1;
    if (h->npeak < 2 || (h->nhist && h->hist[0] == key))
        return;
    memmove(h->hist + 1, h->hist, sizeof h->hist[0] * (HS_HIST - 1));
    h->hist[0] = key;
    if (h->nhist < HS_HIST)
        h->nhist++;
}
static void hs_now(hs_st *h)
{
    const uint32_t now = q_ms();
    uint8_t on[128], c[12];
    int i, n = 0;
    memset(on, 0, sizeof on);
    for (i = 0; i < 128; i++)
        on[i] = h->held[i] > 0;
    for (i = 0; i < h->nrec; i++)
        if (h->newest - h->rms[i] <= HS_JOIN && now - h->newest <= HS_JOIN + HS_SETTLE)
            on[h->rp[i]] = 1;
    for (i = 0; i < 128 && n < 12; i++)
        if (on[i])
            c[n++] = (uint8_t)i;
    h->sounding = (uint8_t)n;
    if (!n) {
        if (h->npeak)
            hs_end(h);
    } else if (!h->ended && h->npeak && hs_within(c, n, h->peak, h->npeak)) {
        ;                                               /* notes let go: the chord stays as it was */
    } else {                                            /* a new chord, or this one grown */
        if (h->npeak && !h->ended && !hs_within(h->peak, h->npeak, c, n))
            hs_end(h);                                  /* (a note it did not hold, and one it held gone: the one before has ended) */
        memcpy(h->peak, c, (size_t)n), h->npeak = (uint8_t)n, h->changed = now, h->spoken = 0, h->ended = 0;
    }
    if (h->npeak >= 2 && !h->ended && !h->spoken && now - h->changed >= HS_SETTLE)
        h->spoken = 1, h->said++;
}
static void hs_note(void *st, const float *v, const fd_znote *in, fd_zout *out)
{
    hs_st *h = st;
    h->hold = v[HV_HOLD] >= 0.5f;
    if (!in->vel) {
        if (h->held[in->pitch] > (out->still ? 1 : 0))  /* (as last_one) */
            h->held[in->pitch]--;
        hs_now(h);
        return;
    }
    z_put(out, in);                                     /* it changes no note */
    if (!roll(v[HV_CHANCE]))                            /* one that misses is not counted */
        return;
    if (h->held[in->pitch] < 255)
        h->held[in->pitch]++;
    if (h->nrec == HS_REC)
        memmove(h->rp, h->rp + 1, HS_REC - 1), memmove(h->rms, h->rms + 1, sizeof h->rms[0] * (HS_REC - 1)), h->nrec--;
    h->newest = q_ms();
    h->rp[h->nrec] = in->pitch, h->rms[h->nrec] = h->newest, h->nrec++;
    hs_now(h);
}
static void hs_tick(void *st, const float *v, int64_t from, int64_t to, fd_zout *out)
{
    hs_st *h = st;
    (void)from, (void)to, (void)out;
    h->hold = v[HV_HOLD] >= 0.5f;
    hs_now(h);
}
static void hs_reset(void *st) { memset(st, 0, sizeof(hs_st)); }
/* 0 'H'; 1 a chord is shown (1), notes make one now (2), it has settled (4); 2 how many pitches shown; 3..10 them,
 * lowest first; 11 how many in the history; 12..43 the history, two bytes each, newest first (pitch classes, bass << 12);
 * 44 how many chords have been said, modulo 256 (the Move says the one shown each time it changes) */
static int hs_view(const void *st, uint8_t *o)
{
    const hs_st *h = st;
    int i;
    const int shown = h->npeak && (h->sounding || h->hold) ? (h->npeak > 8 ? 8 : h->npeak) : 0;
    o[0] = 'H', o[1] = (uint8_t)((shown ? 1 : 0) | (h->sounding ? 2 : 0) | (h->spoken ? 4 : 0)), o[2] = (uint8_t)shown;
    memcpy(o + 3, h->peak, (size_t)shown);
    o[11] = h->nhist;
    for (i = 0; i < h->nhist; i++)
        o[12 + 2 * i] = (uint8_t)(h->hist[i] & 0xff), o[13 + 2 * i] = (uint8_t)(h->hist[i] >> 8);
    o[44] = h->said;
    return 1;
}

const fd_mfxops Z_OPS[MZ_N] = {
    { 0, 0, 0, 0 },
    { mon_note, 0, mon_reset, 0 },
    { tr_note, 0, 0, 0 },
    { sc_note, 0, 0, 0 },
    { ch_note, 0, 0, 0 },
    { mo_note, 0, mo_reset, 0 },
    { ha_note, 0, 0, 0 },
    { ar_note, ar_tick, ar_reset, ar_view },
    { rp_note, rp_tick, rp_reset, rp_view },
    { cd_note, cd_tick, cd_reset, cd_view },
    { rn_note, rn_tick, rn_reset, rn_view },
    { se_note, 0, se_reset, se_view },
    { cr_note, cr_tick, cr_reset, cr_view },
    { rk_note, rk_tick, rk_reset, rk_view },
    { gr_note, gr_tick, gr_reset, gr_view },
    { hs_note, hs_tick, hs_reset, hs_view },
};

/* a new one's numbers beside its values (docs/DEVICES-PLAN.md 1.1.2) */
void z_blob_init(int kind, int16_t *b)
{
    memset(b, 0, sizeof(int16_t) * FD_MBLOB);           /* an arp's: every step AS PLAYED, none transposed; a chord's own: the note alone */
    if (kind == MZ_CROOT) {                             /* MAJ down, SLOP's amount, no swing, the first pattern, a new root starts the walk again */
        b[CB_KEYS] = 4, b[CB_LAST] = 2, b[CB_AMOUNT] = 30, b[CB_SWING] = 50, b[CB_PAT] = 1, b[CB_RETRIG] = 1;
    } else if (kind == MZ_GRIII) {                      /* each voice: at the sixteenths, sixteen steps, its drum, 80 to 127 */
        static const int16_t note[4] = { 36, 38, 42, 37 };
        int vc;
        for (vc = 0; vc < 4; vc++) {
            int16_t *vb = b + 8 * vc;
            static const int16_t layer[4] = { 0, 1, 2, 2 };     /* KICK BD, SNARE SD, HAT HH, PERC HH (11.15) */
            vb[GB_RATE] = 3, vb[GB_LEN] = 16, vb[GB_NOTE] = note[vc], vb[GB_LAYER] = layer[vc], vb[GB_VMIN] = 80, vb[GB_VMAX] = 127;
        }
    }
}
