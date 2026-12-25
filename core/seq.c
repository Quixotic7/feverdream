/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* The clock, the clip launcher and the step sequencer (docs/ARCHITECTURE.md 8, docs/DESIGN.md 7). Runs on the audio
 * thread. Every track has a playhead of its own, moved a step at a time, so a step function on one track puts it
 * out of step with the others, which is what functions are for.
 *
 * This file is two things. First the host of every sequencer (core.h's contract): the clock, launching, the queue of
 * notes, their ends, and the rules no sequencer can break (q_emit, fire, q_hush). Then two sequencers of its own,
 * STEP and LANES, which play a clip's steps. A third, TUMBLE, is in tumble.c. */
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "core.h"
#include "strum.h"
#include "badrec.h"
#include "glide.h"

#define CHUNK 32                /* frames between looks at the clock: three quarters of a millisecond */
#define NEV 1024

fd_seq Q;
void (*q_tap)(int t, int pitch, int vel, int64_t tick);
void (*q_tap_land)(int t, int pitch, int64_t tick);

/* fl: 1 the note has a shape, 2 the first of a step's hits (one that can be landed on), 4 it goes to the next chord's note tw on step ts, which sounds at
 * `to`, and lands there at tick land; 8 the track's shape for new notes. wp: its pitch in the clip; grid: when its step began, and of one struck again (q_again)
 * when it did (docs/M0-AUDIT.md 809) */
enum { EF_SHAPE = 1, EF_HEAD = 2, EF_NEXT = 4, EF_OWN = 8, EF_EARLY = 16 };     /* EF_EARLY: sent ahead of its step (grid) */
typedef struct { int64_t tick; int32_t len; int16_t step; int8_t type, track, clip; uint8_t pitch, vel, slide, fl, wp, tw, to; int16_t ts; int64_t land, grid; } ev_t;
static ev_t E[NEV];
static int ne;
static int64_t g_origin, g_anext;          /* .. and when the arrangement comes to its next sixteenth */
static int g_ff;                                /* a clip is being wound on to where the song is: its notes are not played (2: a strip's, which goes on holding what it does) */
/* what the playheads show and the recorder needs: the step sounding now, when it began, how long it lasts */
static struct { int cur, dur, pre_valid, pre_plays, cdir, skip, step_plays, pr_s, pr_pick, pr_n; int16_t pr_set[FD_CHORD]; int64_t cur_t, pre_at, skip_at; int pre_s, pre_c, pre_ps, skip_c, late; uint32_t pre_cy, skm[4]; } X[FD_NT + 3];      /* (FD_NT + s: strip s's, 242) */
/* .. pre_*: the coming step's early notes were sent ahead (812): the step, its clip, when it begins, in which round and after which step (pre_ps: passed); skip: the coming step a hand has just been recorded
 * on, its clip, when it begins and the pitches, which are sounding: not struck there again */
/* A play head: a track's (0 .. FD_NT - 1), or a strip's (FD_NT + s: return A, return B, the master). A strip's steps are
 * played by the track's own step code (do_step, passes, the functions), on its own clip (part 37; docs/M0-AUDIT.md 242) */
static fd_play *QP(int h) { return h < FD_NT ? &Q.tr[h] : &Q.sx[(h - FD_NT) % 3]; }
static fd_clip *QC(int h, int c) { return h < FD_NT ? &P.t[h].clip[c] : &P.sclip[(h - FD_NT) % 3][(unsigned)c < FD_NCA ? c : 0]; }     /* (a strip's timeline's own clips too, 16 to 79: 515) */
/* a strip's step that is on holds its locks for its length, from its start moved by its nudge; then the strip's own values
 * come back. A step with locks and no note (a ghost step, as on a track) holds them till the next step that locks */
static struct { int64_t on, off; int16_t step; int8_t clip, used; } SE[3][8];
static struct { int64_t until; int on; } SH[3];      /* (pr_set: the places of the pr_n notes that share the step's draw) */
static struct { int on, t, c, step; uint8_t pitch; int64_t tick; } R[8];
/* a kit lane's own playhead (m_lane_own): where it is, which way it runs, when its next step begins, the step last played */
static struct { int pos, dir, last; int64_t next; uint32_t cyc; } LN[FD_NT][FD_NLANE];      /* (cyc: times round, for a condition of its own) */
static int g_cyc = -1;                                  /* a lane set free: the times round its condition counts, in place of the clip's */
static const fd_seqops *OPS[SQ_N];                      /* each kind of sequencer's, from the registry */
static uint16_t g_emit[FD_NT];                          /* notes each track's sequencer has started in the block being made */
/* a bake in hand (q_bake): that track's notes are caught here instead of started, and nothing of its sound is touched */
static struct { int on, t, n, cap; fd_bk *out; ev_t *far; } g_bake;      /* (far: a look ahead's, q_ahead) */
#define BAKING(t) (g_bake.on && g_bake.t == (t))
#define FARING(t) (BAKING(t) && g_bake.far)
static unsigned g_fires = ~0u;                          /* whose notes fire() starts, a bit a track: a radio's come before the others' (BAD RECEPTION, 808) */
static const fd_seqops *seq_of(int t)
{
    const fd_seqops *o = OPS[P.t[t].seq % SQ_N];
    if (P.t[t].type == TY_AUDIO)                        /* whatever its field says: an audio track is driven by the host */
        return &Q_AUDIO;
    return o && o != &Q_AUDIO ? o : &Q_STEP;
}

static uint32_t rnd(void)
{
    Q.rng = Q.rng * 1664525u + 1013904223u;
    return Q.rng >> 8;
}

int q_step_ticks(const fd_clip *c, int step)
{
    (void)step;
    return c->feel ? FD_SPEED_TICKS[c->speed & 7] * 4 / 3 : FD_SPEED_TICKS[c->speed & 7];
}

int64_t q_song_tick(void) { return Q.playing ? Q.tick - g_origin : -1; }
static uint64_t g_frames;
uint32_t q_ms(void) { return (uint32_t)(g_frames * 1000u / FD_SR); }
int64_t q_quant(void)
{
    const int64_t d = Q.tick - g_origin;
    return g_origin + (d + FD_BAR - 1) / FD_BAR * FD_BAR;
}
static int64_t quant_beat(void)                         /* the next beat, from where Play began */
{
    const int64_t d = Q.tick - g_origin, b = FD_STEP * 4;
    return g_origin + (d + b - 1) / b * b;
}
int64_t q_loop_ticks(const fd_clip *c)
{
    const int a = m_clip_start(c);
    int s, n = 0;
    for (s = 0; s < c->len; s++)                        /* (a triplet page's fourth steps are not there) */
        n += !m_dead(c, a + s);
    return (int64_t)(n ? n : 1) * q_step_ticks(c, 0);
}
int q_when(int t, int c)                                /* (a strip's clip's own LAUNCH AT too, at FD_NT + s: 274) */
{
    const int lat = c >= 0 && c < FD_NC ? (t < FD_NT ? P.t[t].clip[c].lat : P.sclip[(t - FD_NT) % 3][c].lat) : CL_PROJ;
    return lat == CL_PROJ || lat >= CL_N ? P.launch % LAT_N : lat - 1;
}

static void push(int type, int64_t tick, int t, int clip, int step, int pitch, int vel, int len, int slide)
{
    ev_t *e;
    if (ne >= NEV)
        return;
    e = &E[ne++];
    e->fl = e->wp = e->tw = e->to = 0, e->ts = 0, e->land = e->grid = 0;
    e->type = (int8_t)type, e->tick = tick, e->track = (int8_t)t, e->clip = (int8_t)clip, e->step = (int16_t)step;
    e->pitch = (uint8_t)pitch, e->vel = (uint8_t)vel, e->len = len, e->slide = (uint8_t)slide;
}

/* A track's notes are to sound: it is not muted or out-soloed, and its instrument is on. A note that is not to
 * sound is not started at all, so a quiet track costs nothing and holds no voices. */
/* the tracks a track's sound goes into, and those its notes go to as well: a bit a track (docs/M0-AUDIT.md 136) */
static unsigned outs_of(int t) { return P.t[t].outs & ~(1u << t) & 0xffu; }
static unsigned evs_of(int t) { return P.t[t].evs & ~(1u << t) & 0xffu; }
static unsigned below(int t)                            /* every track the sound of t passes through, by any of its routes */
{
    unsigned seen = 0, todo = outs_of(t);
    int u;
    while (todo) {
        for (u = 0; !(todo >> u & 1); u++)
            ;
        todo &= ~(1u << u), seen |= 1u << u;
        todo |= outs_of(u) & ~seen;
    }
    return seen & ~(1u << t);
}
static int open_out(int t)                              /* some way of t's sound reaches the master with nothing muted on it */
{
    unsigned seen = 0, todo = 1u << t;
    int u;
    while (todo) {
        for (u = 0; !(todo >> u & 1); u++)
            ;
        todo &= ~(1u << u), seen |= 1u << u;
        if (P.t[u].mute || rc_scene_out(u))
            continue;
        if (!P.t[u].nomst || !outs_of(u))
            return 1;
        todo |= outs_of(u) & ~seen;
    }
    return 0;
}
/* Mute and solo, with routes. A track's way out is itself and every track its sound passes through on the way to
 * the master, by any of its routes. It is shut if every way out has something muted on it. With something soloed,
 * a track is let by if it or anything on its way out is soloed (it is part of what was soloed), and its sound still
 * passes, without its own notes, if a soloed track's sound has no other way to the master than through it. A soloed track that goes to the
 * master itself is heard by that way alone: a track it feeds besides is as shut as any that is not soloed, its sends with it (the owner, 575) */
static unsigned carriers(int t)                         /* the tracks t's sound cannot do without: from each that does not go to the master itself, those it goes into */
{
    unsigned seen = 0, todo = P.t[t].nomst ? outs_of(t) : 0;
    int u;
    while (todo) {
        for (u = 0; !(todo >> u & 1); u++)
            ;
        todo &= ~(1u << u), seen |= 1u << u;
        if (P.t[u].nomst)
            todo |= outs_of(u) & ~seen;
    }
    return seen & ~(1u << t);
}
static int solo_on(int t) { return P.t[t].solo && !rc_scene_out(t); }
static int gate(int t, int carry)
{
    const unsigned mine = below(t) | 1u << t;
    int i, solo = 0, own = 0;
    if (!open_out(t))
        return 0;
    for (i = 0; i < FD_NT; i++)
        solo |= solo_on(i), own |= (mine >> i & 1) && solo_on(i);
    if (!solo || own)
        return 1;
    for (i = 0; carry && i < FD_NT; i++)                /* a soloed track's sound comes through this one */
        if (solo_on(i) && (carriers(i) >> t & 1))
            return 1;
    return 0;
}
int q_open(int t) { return gate(t, 1); }
int q_shut(int t) { return !gate(t, 0); }
int q_heard(int t) { return !(P.t[t].off & OFF_SOUND) && gate(t, 0); }
/* its instrument plays its notes: muted, or not soloed, it plays on and is let down at its fader (core/dsp.c), so its
 * meter still shows what it would sound, greyed (docs/M0-AUDIT.md 135). Switched off, it plays nothing */
int q_plays(int t) { return !(P.t[t].off & OFF_SOUND); }
/* Notes out of the engine as MIDI (docs/M0-AUDIT.md 31): a queue the host empties after every block. A note that
 * begins is refused when the queue is three quarters full; a note that ends is taken until it is quite full, so
 * that under a flood a note is dropped whole rather than left sounding on someone's synth. What moves while a note sounds
 * waits while there are MO_MOVE before it, and goes as it is then: the Move's port takes twenty a block, and a chord that
 * bends would fill the queue, and put every note behind it (809). */
#define MO_MOVE 64
enum { MO_MOVES = -1, MO_NEW, MO_MUST };
static const int MOROOM[3] = { MO_MOVE, FD_NMO * 3 / 4, FD_NMO };
static fd_mev MO[FD_NMO], MP[FD_NMO];
static int nmo, nmp, g_at;              /* how many wait; the frame of the block the stretch being made begins at */
static uint8_t MOC[16][128];             /* each channel's notes out that have begun and not ended */
/* MPE out (docs/M0-AUDIT.md 807), a track's channel FD_MPE: each note on a channel of its own, 2 to 16, whichever is free (all tracks that go out so share
 * them), with its bend and its pressure; what is the track's goes on channel 1. MP1: of each channel, whose it is, the place in the track's row its note has
 * (midifx.c), how many notes sound on it, what was sent of it, and cut: its notes have ended and its place is another note's now, so it stays as it is until
 * it is given out again. at: when its last note ended, or while one sounds, began. MPN: the channel each note went out on, 1 for channel 2, and MPE_LATE: it has
 * ended here, and there was no room to say so; MPA: a note's pressure as it was sent, for a track that goes out on one channel, where it is that key's (0xA0).
 * g_mpsaid: the output a track goes to was told that MPE comes; g_mprng: how far the track's bend goes there, as it was told (0 not known) */
static struct { int8_t t; uint8_t ch, n, cut; int16_t bend, press; uint32_t at; } MP1[16];
#define MPE_LATE 0x80
static uint8_t MPN[FD_NT][128], MPA[FD_NT][128], g_mpsaid[FD_NT], g_mprng[FD_NT], g_mplate;
static char g_mpto[FD_NT][FD_MIDI_DEV];  /* .. and which output that was, by its name */
static uint32_t g_mpat;
static int g_mpev;
static int g_split, g_pages;             /* the host has a socket of its own and pages beside it (the Move); a page is there to take its share */
void q_midi_split(int on) { g_split = on; }
void q_midi_pages(int on) { g_pages = on; if (!on) nmp = 0; }
/* A message goes to the host's queue, and on a host with pages beside it, to theirs, by the track's MIDI To: every
 * output (both), the Move's own socket (the host's), or a device of a page's computer (the pages'). A host without
 * pages beside it (the browser's own engine) takes all of it, and its page picks the device. t: the track, or -1
 * (the clock): the host's alone. must: MO_MUST an end, MO_NEW a beginning, MO_MOVES what moves in between */
static int mo_put(int t, int st, int d1, int d2, int must)
{
    const char *to = t >= 0 ? P.t[t].mto : FD_MIDI_MOVE;
    const int host = !g_split || !to[0] || !strcmp(to, FD_MIDI_MOVE), page = g_split && g_pages && t >= 0 && strcmp(to, FD_MIDI_MOVE);
    const int room = MOROOM[must < 0 ? 0 : must ? 2 : 1];
    if ((host && nmo >= room) || (page && nmp >= room)) {
        Q.dropped += must >= 0;                         /* (a move is not lost, only later) */
        return 0;
    }
    if (host)
        MO[nmo].frame = (uint16_t)g_at, MO[nmo].st = (uint8_t)st, MO[nmo].d1 = (uint8_t)(d1 & 127), MO[nmo].d2 = (uint8_t)(d2 & 127), MO[nmo].t = (int8_t)t, nmo++;
    if (page)
        MP[nmp].frame = (uint16_t)g_at, MP[nmp].st = (uint8_t)st, MP[nmp].d1 = (uint8_t)(d1 & 127), MP[nmp].d2 = (uint8_t)(d2 & 127), MP[nmp].t = (int8_t)t, nmp++;
    return 1;
}
void q_mpe_new(int t) { g_mpsaid[t & (FD_NT - 1)] = g_mprng[t & (FD_NT - 1)] = 0; }          /* (track t goes to another output, or out another way) */
/* what a channel's note has now, where it was not sent: at rest, if its track goes out so no more, or rest says so. how: MO_NEW as a note begins, MO_MOVES while it sounds */
static void mpe_tell(int m, int rest, int how)
{
    int b = 8192, p = 0;
    if (!rest && P.t[MP1[m].t].mo == FD_MPE)
        z_each_at(MP1[m].t, MP1[m].ch, &b, &p);
    if (b - 8192 != MP1[m].bend && mo_put(MP1[m].t, 0xE0 | m, b & 127, b >> 7, b == 8192 ? MO_MUST : how))
        MP1[m].bend = (int16_t)(b - 8192);
    if (p != MP1[m].press && mo_put(MP1[m].t, 0xD0 | m, p, 0, p == 0 ? MO_MUST : how))
        MP1[m].press = (int16_t)p;
}
static int mpe_with(int t, int u) { return P.t[u].mo == FD_MPE && !strcmp(P.t[t].mto, P.t[u].mto); }          /* both go out so, to the same output */
static int mpe_said(int t) { return g_mpsaid[t] && !strcmp(g_mpto[t], P.t[t].mto); }
/* What comes is MPE, on all of the fifteen: said before anything else, once a play for all the tracks that go to that output, for a synth that hears it
 * begins afresh and ends what sounds. 0: no room */
static int mpe_hello(int t)
{
    int u, m;
    if (mpe_said(t))
        return 1;
    g_mprng[t] = 0, g_mpsaid[t] = 0;
    for (u = 0; u < FD_NT && !g_mpsaid[t]; u++)
        g_mpsaid[t] = u != t && mpe_with(t, u) && mpe_said(u);
    memcpy(g_mpto[t], P.t[t].mto, sizeof g_mpto[t]);
    if (g_mpsaid[t])
        return 1;
    for (m = 1; m < 16; m++)                            /* (it puts every channel's bend and pressure to rest there: so are they here, and told again where they are not) */
        if (MP1[m].at && !MP1[m].n && mpe_with(t, MP1[m].t))
            mpe_tell(m, 1, MO_NEW);
    if (!mo_put(t, 0xB0, 101, 0, 0) || !mo_put(t, 0xB0, 100, 6, 1) || !mo_put(t, 0xB0, 6, 15, 1))
        return 0;
    for (u = 0; u < FD_NT; u++)
        if (mpe_with(t, u))
            g_mprng[u] = 0;                             /* (and channel 1 bends two semitones from here on, whatever it was told) */
    return g_mpsaid[t] = 1;
}
/* how far the track's own bend goes on channel 1, said before one that goes out: BEND RANGE */
static int mpe_range(int t)
{
    const int st = m_bend_range(&P.t[t]);
    int u;
    if (g_mprng[t] == st)
        return 1;
    if (!mo_put(t, 0xB0, 101, 0, 0) || !mo_put(t, 0xB0, 100, 0, 1) || !mo_put(t, 0xB0, 6, st, 1))
        return 0;
    for (u = 0; u < FD_NT; u++)
        if (mpe_with(t, u))
            g_mprng[u] = (uint8_t)st;
    return 1;
}
static int mpe_end(int t, int p)                        /* 0: no room, it is said as soon as there is (each_out) */
{
    const int m = MPN[t][p] & 15;
    if (!mo_put(t, 0x80 | m, p, 0, 1)) {
        MPN[t][p] |= MPE_LATE, g_mplate = 1;
        return 0;
    }
    MPN[t][p] = 0, MP1[m].n -= MP1[m].n > 0;
    if (!MP1[m].n)
        MP1[m].at = ++g_mpat;
    return 1;
}
static void mpe_note(int t, int pitch, int vel)
{
    int m, i;
    if (MPN[t][pitch] && !mpe_end(t, pitch))            /* (also one that still sounds as it is struck again) */
        return;
    if (!vel || !mpe_hello(t))
        return;
#define RANK(k) ((MP1[k].n ? 0 : 2) + (!MP1[k].at || MP1[k].t == t))
    for (m = 1, i = 2; i < 16; i++)                     /* one no note is on, this track's or nobody's before another's, the one let go longest ago: a synth may still be bending what rings on it; else the one taken longest ago */
        if (RANK(i) > RANK(m) || (RANK(i) == RANK(m) && MP1[i].at < MP1[m].at))
            m = i;
#undef RANK
    if (MP1[m].at && MP1[m].t != t)                     /* (another's, which may go to another device: left at rest there) */
        mpe_tell(m, 1, MO_NEW);
    MP1[m].t = (int8_t)t, MP1[m].ch = (uint8_t)md_each_of(t, pitch), MP1[m].at = ++g_mpat, MP1[m].cut = 0;
    for (i = 1; i < 16; i++)
        if (i != m && MP1[i].at && !MP1[i].n && MP1[i].t == t && MP1[i].ch == MP1[m].ch)
            MP1[i].cut = 1;
    mpe_tell(m, 0, MO_NEW);
    if (mo_put(t, 0x90 | m, pitch, vel, 0))
        MPN[t][pitch] = (uint8_t)m, MP1[m].n++;
}
/* each note's own bend and pressure out there, once every fourth stretch (3 ms) */
static void each_out(void)
{
    int t, p, m;
    if (++g_mpev & 3)
        return;
    if (g_mplate)                                       /* the ends there was no room for */
        for (g_mplate = 0, t = 0; t < FD_NT; t++)
            for (p = 0; p < 128; p++)
                if (MPN[t][p] & MPE_LATE)
                    mpe_end(t, p);
    for (m = 1; m < 16; m++)
        if (MP1[m].at && (!MP1[m].cut || P.t[MP1[m].t].mo != FD_MPE))
            mpe_tell(m, 0, MO_MOVES);
    for (t = 0; t < FD_NT; t++) {
        const int ch = P.t[t].mo;
        if (ch < 1 || ch > 16)
            continue;
        for (p = 0; p < 128; p++) {
            int b, v = 0;
            if (!MPA[t][p] && !(MOC[ch - 1][p] && md_each_of(t, p)))
                continue;
            if (MOC[ch - 1][p])
                z_each_at(t, md_each_of(t, p), &b, &v);
            if (v != MPA[t][p] && mo_put(t, 0xA0 | (ch - 1), p, v, v == 0 ? MO_MUST : MO_MOVES))
                MPA[t][p] = (uint8_t)v;
        }
    }
}
/* a note of track t goes out, or ends (vel 0), if its notes go out at all. An end whose beginning never went out (the
 * queue was full) is not sent: no end for a note that never began (review G, 153) */
static void mo_note(int t, int pitch, int vel)
{
    const int ch = P.t[t].mo;
    uint8_t *c;
    if (ch == FD_MPE) {
        mpe_note(t, pitch & 127, vel);
        return;
    }
    if (ch < 1 || ch > 16)
        return;
    c = &MOC[ch - 1][pitch & 127];
    if (vel) {
        if (mo_put(t, 0x90 | (ch - 1), pitch, vel, 0) && *c < 255)
            ++*c;
    } else if (*c && mo_put(t, 0x80 | (ch - 1), pitch, 0, 1))
        --*c;
}
/* every note of track t out there ends: the ones the sequencer knows of one by one, and then the message that ends
 * all notes on its channel, for the ones a hand is holding. As MPE each by itself: that message means nothing on a note's channel. And what is bent or pressed
 * there goes to rest at once, on the output and the channel it was sent to, for the track may go to another next */
static void mo_hush(int t)
{
    const int ch = P.t[t].mo;
    int m, p;
    for (p = 0; p < 128; p++) {
        if (MPN[t][p])
            mpe_end(t, p);
        if (MPA[t][p] && ch >= 1 && ch <= 16 && mo_put(t, 0xA0 | (ch - 1), p, 0, 1))
            MPA[t][p] = 0;
    }
    for (m = 1; m < 16 && ch == FD_MPE; m++)
        if (MP1[m].at && MP1[m].t == t)
            MP1[m].cut = 0, mpe_tell(m, 1, MO_NEW);
    if (ch >= 1 && ch <= 16 && mo_put(t, 0xB0 | (ch - 1), 123, 0, 1))
        memset(MOC[ch - 1], 0, sizeof MOC[ch - 1]);
}
int q_ctl_at(int t, int ch, int st, int d1, int d2, int must)
{
    const int rest = st == 0xE0 ? !d1 && d2 == 64 : st == 0xD0 && !d1;
    if (ch == FD_MPE) {                                 /* the track's own: on channel 1 */
        if (!rest && (!mpe_hello(t) || (st == 0xE0 && !mpe_range(t))))
            return 0;
        ch = 1;
    }
    return ch < 1 || ch > 16 ? 1 : mo_put(t, st | (ch - 1), d1, d2, must);
}
int q_ctl_out(int t, int st, int d1, int d2, int must) { return q_ctl_at(t, P.t[t].mo, st, d1, d2, must); }
int q_midi_out_take(fd_mev *out, int max)
{
    const int n = nmo < max ? nmo : max < 0 ? 0 : max;
    memcpy(out, MO, sizeof(fd_mev) * (size_t)n);
    memmove(MO, MO + n, sizeof(fd_mev) * (size_t)(nmo - n));
    nmo -= n;
    return n;
}
int q_midi_page_take(fd_mev *out, int max)
{
    const int n = nmp < max ? nmp : max < 0 ? 0 : max;
    memcpy(out, MP, sizeof(fd_mev) * (size_t)n);
    memmove(MP, MP + n, sizeof(fd_mev) * (size_t)(nmp - n));
    nmp -= n;
    return n;
}
/* Where a note out of a track's MIDI effects goes, or a note of a track that has none (core/midifx.c): its own
 * instrument (own), the tracks its notes also play (fars: through their own MIDI effects), out as MIDI (out). An end
 * goes to all of them */
/* A bake after the MIDI effects (docs/mockups/midifx/NOTES.md 1): what leaves the track's MIDI effects, caught where it
 * would go to its instrument, the other tracks and out, with the tick it left at. key: what the track's own instrument and
 * the synth out there are struck at, another than the pitch where a note that glided away still holds that (core/glide.c) */
static struct { int on, t, n, cap; fd_bk *out; int64_t at, on_at[128]; int on_i[128]; } g_fx;
static int rec_ok(int t);
static void bend_rec(int t, int64_t t1);
static void rec_take(int t, int pitch, int vel);
static void rec_let(int t, int pitch);
void q_deliver(int t, int pitch, int key, int vel, int clip, int step, int slide, int own, unsigned fars, int out)
{
    int u;
    if (g_fx.on && t == g_fx.t) {
        const int p = pitch & 127;
        if (vel) {
            if (g_fx.on_i[p] >= 0)                      /* (the same pitch again: the one before ends) */
                g_fx.out[g_fx.on_i[p]].len = (int)(g_fx.at - g_fx.on_at[p]);
            g_fx.on_i[p] = -1;
            if (g_fx.n < g_fx.cap) {
                fd_bk *e = &g_fx.out[g_fx.n];
                e->tick = g_fx.at, e->len = 0, e->pitch = (uint8_t)p, e->vel = (uint8_t)vel;
                g_fx.on_i[p] = g_fx.n++, g_fx.on_at[p] = g_fx.at;
            }
        } else if (g_fx.on_i[p] >= 0) {
            g_fx.out[g_fx.on_i[p]].len = (int)(g_fx.at - g_fx.on_at[p]);
            g_fx.on_i[p] = -1;
        }
        return;
    }
    if (vel) {
        if (own)
            d_note_on(t, key, vel, clip >= 0 ? &P.t[t].clip[clip] : 0, step, slide);
        if (own && key != pitch)
            d_note_went(t, key, pitch);
        if (own && rx_all)                              /* a BAD RECEPTION hears it: a station's hit (808) */
            rx_struck(t, pitch, vel);
        for (u = 0; u < FD_NT; u++)
            if ((fars >> u & 1) && q_plays(u)) {
                z_on(u, pitch, vel, -1, 0, 0, ZF_TRACK + t, 1, 0, 0);
                if (rec_ok(u))                          /* an armed track writes them as notes played (docs/mockups/midifx/NOTES.md 2, docs/mockups/arm/NOTES.md) */
                    rec_take(u, pitch, vel);
            }
        if (out)
            mo_note(t, key, vel);
        return;
    }
    d_note_off(t, key);
    for (u = 0; u < FD_NT; u++)
        if (fars >> u & 1) {
            z_off_far(u, pitch, t);
            rec_let(u, pitch);
        }
    if (out)                                            /* (only a note that went out ends out there) */
        mo_note(t, key, 0);
}
/* where a note a MIDI effect plays by itself goes (core/midifx.c, z_tick), as fire gives a clip's */
void q_route(int t, int *own, unsigned *fars, int *out)
{
    *fars = gate(t, 0) ? evs_of(t) : 0;
    *own = q_plays(t), *out = P.t[t].mo && gate(t, 0);
}
/* where the clock's lines are counted from: where Play began, or, stopped, the clock's own beginning */
int64_t q_grid0(void) { return Q.playing ? g_origin : 0; }
double q_beats(void) { return (double)(Q.tick - g_origin) / (FD_STEP * 4.0); }
/* a note ends: on its own track, on the track its notes are sent to as well, and out as MIDI if they go out */
#define FD_NSLID 64
static void note_off(int t, int pitch) { z_off(t, pitch, evs_of(t)); }
/* A sequencer starts a note. The host takes it only while the track's sequencer is on, under the block's cap and
 * with room in the queue: past either, the note is dropped whole (it never starts, so it never hangs) and counted. */
static void emit(ev_t e)
{
    const int t = e.track;
    if (BAKING(t)) {
        if (g_bake.far && g_bake.n < g_bake.cap)
            g_bake.far[g_bake.n++] = e;
        else if (!g_bake.far && g_bake.n < g_bake.cap) {
            fd_bk *o = &g_bake.out[g_bake.n++];
            o->tick = e.tick, o->len = e.len, o->pitch = e.pitch, o->vel = e.vel;
        }
        return;
    }
    if (P.t[t].off & OFF_SEQ)
        return;
    if (g_emit[t] >= FD_EVCAP || ne >= NEV - 1) {
        Q.dropped++;
        return;
    }
    if (++g_emit[t] > Q.peak_ev)
        Q.peak_ev = g_emit[t];
    if (P.t[t].nmap)                                    /* its timing thrown late by a random source (docs/M0-AUDIT.md 80): the whole note, its end with it */
        e.tick += md_late(t, e.pitch);
    E[ne++] = e;
}
/* (a sequencer of another kind: its notes are no clip's, and have the track's shape for new notes: TUMBLE, 809) */
void q_emit(int t, int64_t tick, int clip, int step, int pitch, int vel, int len, int slide)
{
    ev_t e = { .tick = tick, .len = len, .step = (int16_t)step, .type = 1, .track = (int8_t)t, .clip = (int8_t)clip, .pitch = (uint8_t)pitch, .vel = (uint8_t)vel, .slide = (uint8_t)slide, .wp = (uint8_t)pitch };
    if (m_sh_heard(&P.t[t].defshape) && m_shape_has(&P.t[t]) != SHH_NONE)
        e.fl = EF_SHAPE | EF_OWN;
    emit(e);
}
static void ended(int t, int pitch, int whole) { note_off(t, pitch); if (gl_on[t]) gl_end(t, pitch, whole); }      /* .. a clip's */
/* .. a clip's that was struck just now: its end waits in the queue (type 0) until its length is up, with how many were struck before it (land), and whose
 * step's early note it is (grid) */
static void ends(const ev_t *e)
{
    static int64_t struck;
    const int n0 = ne;
    push(0, e->tick + e->len, e->track, -1, 0, e->pitch, 0, 0, 0);
    if (ne > n0)
        E[n0].land = ++struck, E[n0].fl = e->fl & EF_EARLY, E[n0].grid = e->grid;
}
/* Track t's clip, its item or its launch is over: the keys its notes hold down go up now, not where the notes were written to end (docs/M0-AUDIT.md 815). The
 * instrument has let go already (d_all_off); this is for the MIDI effects, which would play on, the tracks its notes also play and what goes out as MIDI. The
 * oldest first: a MONO goes back to no key that is about to go up. stays: early notes of the step at that tick stay down, they are the new round's; -1 none */
static int64_t g_stays[FD_NT];                          /* .. where the head was put last: the line whose early notes are the same as before (sent), -1 none */
static void clip_up(int t, int64_t stays)
{
    int i, j;
    for (;;) {
        for (i = 0, j = -1; i < ne; i++)
            if (E[i].type == 0 && E[i].track == t && !((E[i].fl & EF_EARLY) && stays >= 0 && E[i].grid == stays) && (j < 0 || E[i].land < E[j].land))
                j = i;
        if (j < 0)
            return;
        i = E[j].pitch, E[j] = E[--ne];
        ended(t, i, 0);
    }
}
static void keys_up(int t, int64_t stays)
{
    if (z_active(t) || P.t[t].mo || evs_of(t))          /* (nobody else hears them: as it always was, to the last bit) */
        clip_up(t, stays);
}
void q_cut(int t, int pitch)
{
    int i;
    for (i = 0; i < ne; i++)
        if (E[i].type == 0 && E[i].track == t && E[i].pitch == pitch) {
            E[i--] = E[--ne];
            ended(t, pitch, 0);
        }
}
int q_comes(int t, int clip, int step, int wp)
{
    int i;
    for (i = 0; i < ne; i++)
        if (E[i].type == 1 && E[i].track == t && E[i].clip == clip && E[i].step == step && E[i].wp == wp && (E[i].fl & EF_HEAD))
            return 1;
    return 0;
}
/* the track falls silent now: its sounding notes end and nothing of its waits to start or to end */
void q_hush(int t)
{
    int i;
    for (i = 0; i < ne; i++)
        if (E[i].track == t && E[i].type) {
            if (E[i].type == 1 && (E[i].fl & EF_EARLY) && E[i].grid == X[t].pre_at)
                X[t].pre_valid = 0;                     /* (early notes not struck yet: they come with their step, 812) */
            E[i--] = E[--ne];
        }
    z_hush(t);                                          /* what its MIDI effects put out ends wherever it went, and they begin again */
    keys_up(t, -1);                                     /* (as in silence: 815) */
    for (i = 0; i < ne; i++)                            /* (what of its sounded, the zone's far end knew and ended) */
        if (E[i].track == t)
            E[i--] = E[--ne];
    mo_hush(t);
    for (i = 0; i < 8; i++)
        if (R[i].on && R[i].t == t)
            R[i].on = 0;
    d_all_off(t);
}

static void rn_reset(void), rn_stopped(void), rn_before(int64_t t1), rn_after(int t), rn_began(int t, int64_t at);      /* (a new clip being recorded: below, 365, 383) */
static void rt_step(int wrapped), rt_begin(void), rt_end_now(void);      /* (.. and onto the timeline: 616) */
static struct { int8_t t, cl; uint8_t st; int at, len, end16; } RT;      /* st: 0 none, 1 waiting to begin, 2 recording */
static void rn_off(void), rn_off_at(int64_t at), rec_lost(int why, int again);
typedef __typeof__(X[0]) xt;
static void do_step(int t), ahead(int t), move(fd_play *p, const fd_clip *c, int by);
static int comes(int t, int64_t at, int s, fd_play *as), enters(const fd_clip *c, int64_t off, fd_play *q), in_round(int t, const fd_clip *c, int s, int pitch, uint32_t cycle, int passed);
static void unsend(int t, int64_t at)                  /* the early notes sent ahead of steps that begin at `at` or later: those steps do not come */
{
    int i;
    for (i = 0; i < ne; i++)
        if (E[i].type == 1 && E[i].track == t && (E[i].fl & EF_EARLY) && E[i].grid >= at)
            E[i--] = E[--ne];
}
static void wrong_round(int t, int64_t at, int wp, uint32_t cycle, int passed)     /* .. and of the step at `at`, of pitch wp (-1: any), that do not play in the round it comes in */
{
    int i;
    for (i = 0; i < ne; i++)
        if (E[i].type == 1 && E[i].track == t && (E[i].fl & EF_EARLY) && E[i].grid == at && (wp < 0 || E[i].wp == wp) && !in_round(t, &P.t[t].clip[E[i].clip], E[i].step, E[i].wp, cycle, passed))
            E[i--] = E[--ne];
}
/* .. a note that would not play in the round its step comes in as things stand (a launch waits): its hits are held back to the step's line and asked again
 * there, since the launch may yet be taken back */
static void hold_back(const ev_t *e)
{
    const int64_t by = e->grid - e->tick;
    int i;
    for (i = 0; i < ne; i++)
        if (E[i].type == 1 && E[i].track == e->track && (E[i].fl & EF_EARLY) && E[i].grid == e->grid && E[i].wp == e->wp)
            E[i].tick += by;
    E[ne] = *e, E[ne++].tick += by;
    X[e->track].late = 1;
}
/* the step a head at `pos` of its clip comes to: past those a triplet clip leaves out */
static int live_step(const fd_clip *c, int pos)
{
    const int a = m_clip_start(c), n = c->len < 1 ? 1 : c->len;
    int guard = 4;
    while (guard-- && m_dead(c, a + pos))
        pos = (pos + 1) % n;
    return a + pos;
}
/* .. whether it comes in another round than its early notes were asked in: a launch came since, or was taken back */
static int other_round(const xt *x, const fd_play *p) { return x->pre_cy != p->cycle || x->pre_ps != p->passed; }
/* A head has been put somewhere (w: what it was about to do). 1: its clip comes to the very step whose early notes went ahead, then too, so they are not struck again */
static int again_on(int h, const xt *w)
{
    const fd_play *p = QP(h);
    if (!w->pre_valid || w->pre_at != p->next || p->clip < 0 || w->pre_c != p->clip || w->pre_s != live_step(QC(h, p->clip), p->pos))
        return 0;
    X[h].pre_valid = 1, X[h].pre_plays = w->pre_plays, X[h].step_plays = w->step_plays, X[h].pre_at = w->pre_at, X[h].pre_s = w->pre_s, X[h].pre_c = w->pre_c, X[h].pre_cy = w->pre_cy, X[h].pre_ps = w->pre_ps;
    X[h].pr_s = w->pr_s, X[h].pr_pick = w->pr_pick, X[h].pr_n = w->pr_n, memcpy(X[h].pr_set, w->pr_set, sizeof X[h].pr_set);
    return 1;
}
/* The clip a track plays is about to begin again, at `at` or in the step that comes then, and an early note of that step sounds already (it is not struck again): the
 * clip runs on, as it does from its end to its beginning inside one item. So nothing is cut there but what the round before still holds (815) */
static int runs_on(int t, int clip, int64_t at)
{
    const xt *x = &X[t];
    int i;
    if (clip < 0 || !x->pre_valid || x->pre_c != clip || x->pre_at < at)
        return 0;
    for (i = 0; i < ne; i++)
        if (E[i].type == 0 && E[i].track == t && (E[i].fl & EF_EARLY) && E[i].grid == x->pre_at)
            return 1;
    return gl_on[t] && gl_from(t, clip, x->pre_s);      /* (a note that goes to the next has no end here) */
}
static void sent(int t, int64_t at, const xt *w)       /* .. a track's, at `at`: any other early notes do not come */
{
    if (BAKING(t))
        return;
    g_stays[t] = again_on(t, w) ? X[t].pre_at : -1;
    if (g_stays[t] < 0)
        unsend(t, at);
}
static void head_to(int t, int64_t at)
{
    fd_play *p = &Q.tr[t];
    const fd_clip *c = p->clip >= 0 ? &P.t[t].clip[p->clip] : 0;
    p->dir = c && c->dir == DIR_REV ? -1 : 1;
    p->pos = p->dir < 0 && c ? c->len - 1 : 0;
    p->rep = p->reps = 0, p->started = 0, p->cycle = 0, p->passed = 1;
    p->next = at, p->t0 = at;
    X[t].cur = -1, X[t].pre_valid = 0, X[t].cdir = c ? c->dir : 0;
    {
        int l;
        for (l = 0; l < FD_NLANE; l++) {
            LN[t][l].dir = c && m_lane_dir(c, l) == DIR_REV ? -1 : 1;
            LN[t][l].pos = c && LN[t][l].dir < 0 ? m_lane_len(c, l) - 1 : 0;
            LN[t][l].next = at, LN[t][l].last = -1, LN[t][l].cyc = 0;
        }
    }
    if (c && seq_of(t)->launch)
        seq_of(t)->launch(t, at);
    rn_began(t, at);                                    /* (a new clip being recorded counts its bars from here: 383) */
}
static void start_head(int t, int64_t at)
{
    const xt w = X[t];
    head_to(t, at);
    sent(t, at, &w);
}
/* start the head `off` ticks into its clip (docs/mockups/arranger/NOTES.md 2): the steps before are passed over unheard,
 * as they would have gone, so the step under the playhead is the one that would be there. A sequencer of its own
 * (TUMBLE, an arp's) begins afresh; an audio clip reads its sound from there */
static void lanes_run(int t, int64_t until);
#define WINDS 65536                                     /* the steps a clip is wound on by, at the most: 2048 bars of one item at 2X, the fastest (one left behind would play them all at once, 812) */
static void start_at(int t, int64_t at, int64_t off)
{
    fd_play *p = &Q.tr[t];
    const fd_seqops *o;
    int guard = WINDS;
    const xt w = X[t];
    if (off <= 0 || p->clip < 0) {
        start_head(t, at);
        return;
    }
    head_to(t, at - off);
    p->t0 = at;
    o = seq_of(t);
    if (o != &Q_STEP && o != &Q_LANES) {
        g_stays[t] = -1, unsend(t, at);
        return;
    }
    g_ff = 1;
    if (P.t[t].type == TY_KIT && o == &Q_LANES)
        lanes_run(t, at);
    while (p->next < at && guard--)
        do_step(t);
    g_ff = 0;
    p->t0 = at;
    sent(t, at, &w);
    if (p->next > at && !X[t].pre_valid)                /* (entered in the middle of a step: the next one's early notes are still to come) */
        ahead(t);
}
void q_restart(int t)
{
    if (Q.playing && Q.tr[t].clip >= 0)
        start_head(t, Q.tick);
}

int q_lane_step(int t, int lane)
{
    const fd_play *p = &Q.tr[t];
    if (!Q.playing || p->clip < 0)
        return -1;
    return m_lane_own(&P.t[t], &P.t[t].clip[p->clip], lane) ? LN[t][lane & (FD_NLANE - 1)].last : q_step(t);
}

void q_init(void)
{
    int t;
    memset(&Q, 0, sizeof Q);
    memset(MP1, 0, sizeof MP1), memset(MPN, 0, sizeof MPN), memset(MPA, 0, sizeof MPA), memset(g_mpsaid, 0, sizeof g_mpsaid), memset(g_mprng, 0, sizeof g_mprng), g_mpat = 0, g_mpev = 0, g_mplate = 0;
    rn_reset();
    Q.rng = 4242;
    ne = 0;
    for (t = 0; t < SQ_N; t++)
        OPS[t] = r_type_seq(t) ? r_type_seq(t)->seq : &Q_AUDIO;
    for (t = 0; t < FD_NT; t++) {
        Q.tr[t].clip = 0, Q.tr[t].queued = -1, X[t].skip = -1;
        start_head(t, 0);
    }
    for (t = 0; t < 3; t++)                             /* the strips' clips: the first playing, as a track's is, so a lock made on it is heard at once
                                                           (none until one was launched before: the owner's locks went unheard, docs/M0-AUDIT.md 236) */
        Q.sx[t].clip = 0, Q.sx[t].queued = -1, Q.sxcur[t] = -1;
}

static void silence(void)
{
    int t;
    for (t = 0; t < FD_NT; t++)
        z_hush(t), keys_up(t, -1), d_all_off(t);        /* (its MIDI effects begin again first, so that no key that goes up strikes another; a RAKE keeps what is held over it, and a clip holds nothing any more: 815) */
    for (t = 0; t < FD_NT; t++)
        mo_hush(t), X[t].pre_valid = 0;                 /* (nothing of theirs is sent ahead any more) */
    ne = 0;
    memset(R, 0, sizeof R);
    if (rx_all)
        rx_notes_stop();
}

/* ------------------------------------------------------------------ the arrangement
 * While Q.arr is set the timeline chooses each track's clip: at every bar the track plays the item that covers it, from
 * that clip's start when the item begins there, and rests where there is none. An item entered part way through (the
 * transport started inside it, or the loop jumped into it) plays its clip from the start, not from the middle. */
/* Touch (core.h, 518): the values the hand holds while knob moves go into the lanes */
#define NTOUCH 16
static struct { int8_t on, h; uint8_t param; uint32_t inst; float v; int last; } TCH[NTOUCH];
static int fol(int h);
static volatile int g_tfull;
int q_touch_full(void) { const int v = g_tfull; g_tfull = 0; return v; }
static void touch_write(int i)                         /* its lane at the playhead: the points since the last it wrote taken out, one put there */
{
    fd_tline *tl = m_tl(&P, TCH[i].h);
    const int lane = m_al_find(tl, TCH[i].inst, TCH[i].param), pos = Q.apos;
    if (lane < 0 || !Q.playing || !fol(TCH[i].h))
        return;
    const int from = TCH[i].last >= 0 && TCH[i].last < pos ? TCH[i].last + 1 : pos;
    if (tl->napt >= FD_NAPT) {                          /* the row holds all the points it can: nothing is taken out that nothing can be put in for (599) */
        int k, some = 0;
        for (k = 0; k < tl->napt && !some; k++)
            some = tl->apt[k].lane == lane && tl->apt[k].pos >= from && tl->apt[k].pos <= pos;
        if (!some) {
            g_tfull = 1;
            return;
        }
    }
    m_apt_clear(tl, lane, from, pos + 1);
    m_apt_set(tl, pos, lane, TCH[i].v);
    TCH[i].last = pos;
    Q.touched_arr |= (uint16_t)(1u << TCH[i].h);
}
int q_touching(int h, uint32_t inst, int param)
{
    int i;
    for (i = 0; i < NTOUCH; i++)
        if (TCH[i].on && TCH[i].h == h && TCH[i].inst == inst && TCH[i].param == param)
            return 1;
    return 0;
}
void q_touch(int h, uint32_t inst, int param, float v, int on)
{
    int i, free_at = -1;
    for (i = 0; i < NTOUCH; i++) {
        if (TCH[i].on && TCH[i].h == h && TCH[i].inst == inst && TCH[i].param == param)
            break;
        if (!TCH[i].on && free_at < 0)
            free_at = i;
    }
    if (!on) {
        if (i < NTOUCH)
            TCH[i].on = 0;
        return;
    }
    if (i == NTOUCH) {
        if (free_at < 0)
            return;
        i = free_at, TCH[i].on = 1, TCH[i].h = (int8_t)h, TCH[i].inst = inst, TCH[i].param = (uint8_t)param, TCH[i].last = -1;
    }
    TCH[i].v = v;
    touch_write(i);                                     /* (heard and written at once, then each sixteenth while it is held) */
}
void q_touch_end(void) { memset(TCH, 0, sizeof TCH); }
static int mix_touched(int h)                           /* its mixer's values the hand holds, a bit each (MX_*) */
{
    int i, m = 0;
    for (i = 0; i < NTOUCH; i++)
        if (TCH[i].on && TCH[i].h == h && !TCH[i].inst && TCH[i].param <= MX_LMUTE)
            m |= 1 << TCH[i].param;
    return m;
}
static void touch_all(void)
{
    int i;
    for (i = 0; i < NTOUCH; i++)
        if (TCH[i].on)
            touch_write(i);
}
static int tl_touched(int h, const fd_alane *a) { return q_touching(h, a->inst, a->param); }
/* a macro moves the value it holds from where the lane has it as it moves it from where its knob stood, its MIN: by as much (811) */
static float mac_by(int h, uint32_t inst, int param, float v, float way)
{
    const fd_mm *k = m_mm(&P, h);
    const fd_map *m = k->nmap ? mm_map_held(k, inst, param) : 0;
    const float by = m ? way * (m->b - m->a) * k->mac[m->src] : 0;
    fd_inst in;
    const fd_param *q = by != 0 && r_find(&P, h, inst, &in) ? dev_param(in.ty->dev, param) : 0;
    return q ? m_par_stored(q, m_par_norm(q, v) + by) : v;
}
static float mac_on(int h, uint32_t inst, int param, float v) { return mac_by(h, inst, param, v, 1); }
float q_mac_off(int h, uint32_t inst, int param, float v) { return mac_by(h, inst, param, v, -1); }
/* what a timeline's lanes of its mixer hold at pos: a bit a value (MX_*); a strip's MIX counts its values its own way (SX_MIX_INST) */
static int tl_mix(int h, float pos, float *v)
{
    const int m = m_apt_all(m_tl(&P, h), pos, v) & ~mix_touched(h);
    int i;
    for (i = 0; i < MX_LMUTE; i++)
        if (m >> i & 1 && (h < FD_NT || i == MX_LEVEL || i == MX_PAN))
            v[i] = mac_on(h, h < FD_NT ? P.t[h].id_mix : SX_MIX_INST(h - FD_NT), h < FD_NT ? i : i == MX_PAN, v[i]);
    return m;
}
/* what a timeline's lanes of devices' values (not its mixer's) hold at pos, as locks: how many (516); a value the hand holds is the hand's (518) */
static int tl_locks(int h, const fd_tline *tl, float pos, fd_lock *out)
{
    int i, n = 0, has;
    for (i = 0; i < tl->nal; i++)
        if (tl->al[i].inst && !tl_touched(h, &tl->al[i])) {
            const float v = m_apt_value(tl, i, pos, tl->al[i].jump, &has);
            if (has)
                out[n].inst = tl->al[i].inst, out[n].param = tl->al[i].param, out[n].step = 0, out[n].v = mac_on(h, tl->al[i].inst, tl->al[i].param, v), n++;
        }
    return n;
}
static int fol(int h) { return P.afol >> h & 1 && !rc_scene_on(); }       /* track (or strip) h follows its arrangement (517) */
static int arr_ix(int h) { return rc_tl(h) ? -1 : m_arr_at(m_tl(&P, h), Q.apos); }      /* the item under the playhead; none while the track is recorded onto (593) */
static void arr_now(int64_t at, int force)             /* (the strips' timelines too, at FD_NT + s: 515; those that follow it, 517) */
{
    int t;
    for (t = 0; t < FD_NT + 3; t++) {
        fd_play *p = QP(t);
        if (!fol(t))
            continue;
        const fd_tline *tl = m_tl(&P, t);
        const int i = arr_ix(t), want = i < 0 ? -1 : tl->arr[i].clip;
        if (want < 0 && p->clip < 0 && p->queued == -1)
            continue;
        if (force || want != p->clip || (i >= 0 && (int)tl->arr[i].at == Q.apos)) {
            p->queued = (int8_t)(want < 0 ? -2 : want), p->qtick = at;
            p->qoff = i < 0 ? 0 : (int64_t)(Q.apos - (int)tl->arr[i].at + tl->arr[i].off) * FD_STEP;      /* counted from the item's start */
        }
    }
}
/* Recording the session into the arrangement: at each bar, what every track is playing is laid on that bar of the
 * timeline, joined to the item before it when that is the same clip carrying on; a track at rest leaves the bar empty.
 * The strips' too, as the tracks' (515) */
static int arr_left(const fd_tline *k, int a, int b)   /* how many items a row has with its sixteenths from a up to (not at) b emptied: one cut round is two */
{
    int i, n = 0;
    for (i = 0; i < k->na; i++)
        n += ((int)k->arr[i].at < a) + ((int)k->arr[i].at + k->arr[i].len > b);
    return n;
}
/* A row holds 64 items. Where what a track plays, or its rest, takes one more, it is not written, and what lies there stays (813: it was cut first, and nothing put
 * there): not from its launch on to the track's next one, as the end of it alone would be laid from the clip's first step. Told once a row and writing */
static uint16_t g_arfull, g_arout;                      /* the rows told of since the writing began; those whose track plays what was not written, and what that is */
static struct { int64_t t0; int clip; } g_arno[FD_NT + 3];
static void arr_rec(int64_t from)                      /* from: the tick this sixteenth began */
{
    int t, full = 0;
    for (t = 0; t < FD_NT + 3; t++) {
        fd_tline *k = m_tl(&P, t);
        const fd_play *pl = QP(t);
        const int clip = pl->clip;
        const uint16_t row = (uint16_t)(1u << t);
        int i;
        if (fol(t))                                     /* (one that follows its arrangement plays it, and it is left as it is: answer 10, 517) */
            continue;
        if (g_arout & row) {
            if (g_arno[t].t0 == pl->t0 && g_arno[t].clip == clip)
                continue;
            g_arout &= (uint16_t)~row;
        }
        if (k->na + 2 > FD_NARR) {                      /* (this sixteenth can add two: the later part of an item cut round, and the clip. As below: joined, or laid from a) */
            const int b = Q.apos > 0 ? m_arr_at(k, Q.apos - 1) : -1, join = clip >= 0 && b >= 0 && k->arr[b].clip == clip && pl->t0 < from - FD_STEP;
            const int a = clip >= 0 && !join && Q.apos > 0 && pl->t0 >= from - FD_STEP && from - pl->t0 >= FD_STEP / 2 ? Q.apos - 1 : Q.apos;
            if (arr_left(k, a, Q.apos + 1) + (clip >= 0 && !join) > FD_NARR) {
                g_arout |= row, g_arno[t].t0 = pl->t0, g_arno[t].clip = clip;
                full |= !(g_arfull & row), g_arfull |= row;
                continue;
            }
        }
        if (m_arr_at(k, Q.apos) >= 0 || clip >= 0)
            Q.touched_arr |= row;
        m_arr_clear(k, Q.apos, 1);
        if (clip < 0)
            continue;
        i = Q.apos > 0 ? m_arr_at(k, Q.apos - 1) : -1;
        if (i >= 0 && k->arr[i].clip == clip && (int)k->arr[i].at + k->arr[i].len == Q.apos && pl->t0 < from - FD_STEP)
            k->arr[i].len++;                            /* the same clip carrying on; launched again here, it is an item of its own */
        else if (Q.apos > 0 && pl->t0 >= from - FD_STEP && from - pl->t0 >= FD_STEP / 2)
            m_arr_put(k, Q.apos - 1, 2, clip);          /* launched in the first half of the sixteenth just gone: it begins there, the nearest */
        else
            m_arr_put(k, Q.apos, 1, clip);
    }
    if (full)
        rec_lost(RL_ITEMS, 1);                          /* (several rows found full at once: one count, which the page has three bits of) */
}
/* where the timeline's clock is, in sixteenths from its start: 1 while the arrangement plays, or the session is being
 * written into it */
int q_arr_pos(float *pos)
{
    float p;
    if (!Q.playing)                                     /* (the arrangement's clock runs whenever the clock does: 517) */
        return 0;
    p = (float)Q.apos + 1.0f - (float)(g_anext - Q.tick) / (float)FD_STEP;
    *pos = p < 0 ? 0 : p;
    return 1;
}
void q_arr_rec(int on)
{
    if (on && !Q.arec)
        g_arfull = g_arout = 0;
    Q.arec = on != 0;                                   /* (the clock runs on as it was: written from the sixteenth it comes to next, 517) */
}
/* A jump that waits (ARR_SEEK b 1; the arranger on the Move, decided 12: 611): while playing, the playhead goes to its place on the launch quantize's
 * next line, as a clip launch begins there; at once with the clock stopped or LAUNCH AT at once. A plain seek, or another jump, takes its place; a stop
 * lands it */
static int64_t g_jat = -1;
static int g_jpos;
void q_arr_jump(int pos)
{
    pos = pos < 0 ? 0 : pos > FD_ARR_END ? FD_ARR_END : pos;
    if (!Q.playing || P.launch % LAT_N == LAT_ONCE) {
        q_arr_seek16(pos);
        return;
    }
    g_jat = P.launch % LAT_N == LAT_BEAT ? quant_beat() : q_quant(), g_jpos = pos;
}
int q_arr_jump_wait(int *pos)
{
    if (pos)
        *pos = g_jat >= 0 ? g_jpos : -1;
    return g_jat >= 0;
}
void q_arr_seek16(int pos)
{
    g_jat = -1;
    if (RT.st && Q.rec && Q.playing) {                  /* a move of the playhead ends notes recorded onto the timeline at once, and Record with them (616) */
        rt_end_now();
        rn_off();
    } else
        rt_end_now();
    Q.apos = pos < 0 ? 0 : pos > FD_ARR_END ? FD_ARR_END : pos;
    if (Q.playing)
        arr_now(Q.tick, 1), g_anext = Q.tick + FD_STEP;
}
void q_arr_seek(int bar) { q_arr_seek16(bar * 16); }
void q_arr_follow(int h, int on)
{
    const uint16_t was = P.afol;
    if (h < 0 || h >= FD_NT + 3)
        return;
    P.afol = (uint16_t)(on ? P.afol | 1u << h : P.afol & ~(1u << h));
    Q.arr = P.afol != 0;
    if (on && !(was >> h & 1) && Q.playing) {           /* back on its arrangement: from where the playhead is, at once */
        fd_play *p = QP(h);
        const fd_tline *tl = m_tl(&P, h);
        const int i = arr_ix(h), want = i < 0 ? -1 : tl->arr[i].clip;
        p->queued = (int8_t)(want < 0 ? -2 : want), p->qtick = Q.tick;
        p->qoff = i < 0 ? 0 : (int64_t)(Q.apos - (int)tl->arr[i].at + tl->arr[i].off) * FD_STEP + (Q.tick - (g_anext - FD_STEP));
        if (p->qoff < 0)
            p->qoff = 0;
    }
}
/* a timeline changed under a track (or strip) that follows it, while playing: its player at once to what it holds under the playhead, from the
 * playhead's place, as ARR_BACK does; what it plays or waits for already, as it is (the design session's answer 14, 517) */
void q_arr_resync(int h)
{
    fd_play *p;
    const fd_tline *tl;
    int i, want;
    if (h < 0 || h >= FD_NT + 3 || !fol(h) || !Q.playing)
        return;
    p = QP(h), tl = m_tl(&P, h);
    i = arr_ix(h), want = i < 0 ? -1 : tl->arr[i].clip;
    if (p->queued != -1 ? p->queued == (want < 0 ? -2 : want) : p->clip == want)
        return;
    p->queued = (int8_t)(want < 0 ? -2 : want), p->qtick = Q.tick;
    p->qoff = i < 0 ? 0 : (int64_t)(Q.apos - (int)tl->arr[i].at + tl->arr[i].off) * FD_STEP + (Q.tick - (g_anext - FD_STEP));
    if (p->qoff < 0)
        p->qoff = 0;
}
void q_arr_landed(int h)
{
    fd_play *p = QP(h);
    if (h >= 0 && h < FD_NT && fol(h) && Q.playing && p->clip < 0 && p->queued != -2)
        p->queued = -1, p->qoff = 0;                    /* (the sixteenth about to begin says what is heard from it on: arr_now) */
}
/* the timeline's next bar (593): its clock and the song's need not share their bars, the playhead having been put anywhere */
int64_t q_arr_bar(int *at)
{
    int64_t tk = g_anext;
    int p = Q.apos, i;
    if (p % 16 == 0 && Q.tick <= g_anext - FD_STEP) {   /* on one now */
        *at = p;
        return Q.tick;
    }
    for (i = 0; i < 17; i++, tk += FD_STEP) {
        p++;
        if (P.loop_n && p == (int)(P.loop_a + P.loop_n)) {
            *at = (int)P.loop_a;
            return tk;
        }
        if (p % 16 == 0)
            break;
    }
    *at = p;
    return tk;
}
int64_t q_arr_wrap(int64_t t1) { return Q.playing && P.loop_n && g_anext < t1 && Q.apos + 1 == (int)(P.loop_a + P.loop_n) ? g_anext : -1; }
void q_arr_mode(int on)
{
    int h;
    for (h = 0; h < FD_NT + 3; h++)
        q_arr_follow(h, on);
}
float q_arr_frac(void)                                  /* how far through its bar the timeline is */
{
    const float f = ((float)(Q.apos & 15) + 1.0f - (float)(g_anext - Q.tick) / (float)FD_STEP) / 16.0f;
    return Q.playing ? (f < 0 ? 0 : f > 1 ? 1 : f) : (float)(Q.apos & 15) / 16.0f;     /* (with the clock stopped, the sixteenth it stands on: 568) */
}

/* The host's own (docs/M0-AUDIT.md 100). A count-in: with Record on, Play is answered by so many bars of the
 * metronome before the clock starts. The clock sent out as MIDI: twenty-four to the quarter note while it runs, a
 * Start before the first and a Stop when it stops */
static int g_cin_bars, g_cin_go, g_clk;
static int64_t g_cin_from, g_cin_end;
void q_count_in(int bars) { g_cin_bars = bars < 0 ? 0 : bars > 2 ? 2 : bars; }
void q_clock_out(int on) { g_clk = on != 0; }
int q_counting(void)                                    /* the beats still to come of a count-in; 0: none is running */
{
    return g_cin_end ? (int)((g_cin_end - Q.tick + FD_STEP * 4 - 1) / (FD_STEP * 4)) : 0;
}
static void sx_start(int s, int64_t at);
static void sx_start_at(int s, int64_t at, int64_t off);
static void sx_unhold(int s);
void q_play(int on)
{
    int t;
    if (on && (Q.rec || (rc_tl_go() && !rc_get()->rn)) && g_cin_bars && !g_cin_go && !Q.playing) {     /* counted in first: q_process starts the clock (a render is not: 805) */
        if (!g_cin_end)
            g_cin_from = Q.tick, g_cin_end = Q.tick + (int64_t)g_cin_bars * FD_BAR;
        return;
    }
    if (!on && g_cin_end) {                             /* stopped while it counts: nothing starts */
        g_cin_end = 0;
        rn_stopped();                                   /* (and a new clip waiting to be recorded is empty again, Record off with it: 383) */
        return;
    }
    if (g_clk && on != Q.playing)
        mo_put(-1, on ? 0xFA : 0xFC, 0, 0, 1);
    if (on) {                                           /* a synth plugged in since is told again that MPE comes (807); not while a hand holds or bends something there, which that would end */
        int m, any = 0;
        for (m = 1; m < 16; m++)
            any |= MP1[m].n;
        for (t = 0; t < FD_NT; t++)
            any |= P.t[t].mo == FD_MPE && z_ctl_sent(t);
        if (!any)
            memset(g_mpsaid, 0, sizeof g_mpsaid);
    }
    if (on) {
        unsigned over = 0;                              /* the tracks whose clip gives way: a bit each */
        g_origin = Q.tick;
        if (g_jat >= 0)                                 /* pressed while it runs, a jump waiting: it lands now, as the clips that wait do (its line was counted from the old start) */
            q_arr_seek16(g_jpos);
        if (RT.st == 1 && Q.apos == RT.at)              /* notes onto the timeline from the playhead, as the clock starts (616) */
            rt_begin();
        for (t = 0; t < FD_NT + 3; t++) {               /* from the sixteenth the arrangement is on, each item from where the song is in it (the strips' too: 515);
                                                           those that follow it (517). The others pick up their session's clips */
            const fd_tline *tl = m_tl(&P, t);
            fd_play *p = QP(t);
            const int i = arr_ix(t);
            if (!fol(t))
                continue;
            if (t < FD_NT && p->queued != -1)
                d_all_off(t), over |= 1u << t;          /* (what sounded where the jump left from, as at its line) */
            p->clip = (int8_t)(i < 0 ? -1 : tl->arr[i].clip), p->queued = -1;
            p->qoff = i < 0 ? 0 : (int64_t)(Q.apos - (int)tl->arr[i].at + tl->arr[i].off) * FD_STEP;
        }
        g_anext = Q.tick + FD_STEP;
        for (t = 0; t < FD_NT; t++) {
            if (Q.tr[t].queued != -1) {                 /* pressed while it runs: what waits is carried out, a stop too, as at its line (what sounds of the old clip ends) */
                d_all_off(t), over |= 1u << t;
                Q.tr[t].clip = (int8_t)(Q.tr[t].queued == -2 ? -1 : Q.tr[t].queued);
            }
            Q.tr[t].queued = -1;
            d_lay_rewind(t);                            /* a pad's layers take their turns from the first again: the same from every start */
            start_at(t, Q.tick, fol(t) ? Q.tr[t].qoff : 0);
            Q.tr[t].qoff = 0;
            if (over >> t & 1)
                keys_up(t, g_stays[t]);
        }
        for (t = 0; t < 3; t++) {                       /* the strips' clips from their first step too (230) */
            if (Q.sx[t].queued != -1)
                Q.sx[t].clip = (int8_t)(Q.sx[t].queued == -2 ? -1 : Q.sx[t].queued);
            Q.sx[t].queued = -1;
            sx_start_at(t, Q.tick, fol(FD_NT + t) ? Q.sx[t].qoff : 0);
            Q.sx[t].qoff = 0;
        }
        if (Q.arec)                                     /* the session, written down from its first sixteenth */
            g_arfull = g_arout = 0, arr_rec(Q.tick);
        Q.playing = 1;
    } else {
        if (g_jat >= 0)                                 /* a jump that waited lands now (611) */
            Q.apos = g_jpos, g_jat = -1;
        rn_stopped();                                   /* a new clip being recorded ends where it got to, and Record with it (365) */
        Q.playing = 0;
        silence();
        for (t = 0; t < FD_NT; t++) {
            if (Q.tr[t].queued >= 0)
                Q.tr[t].clip = Q.tr[t].queued;
            else if (Q.tr[t].queued == -2)
                Q.tr[t].clip = -1;
            Q.tr[t].queued = -1;
            X[t].cur = -1;
        }
        for (t = 0; t < 3; t++) {                       /* (the strips' locks let go: their values as they stand) */
            if (Q.sx[t].queued >= 0)
                Q.sx[t].clip = Q.sx[t].queued;
            else if (Q.sx[t].queued == -2)
                Q.sx[t].clip = -1;
            Q.sx[t].queued = -1, Q.sxcur[t] = -1;
            x_slock_clear(t), sx_unhold(t);             /* (.. and a held step's modulators' key, as a clip stopped lets it go: BETA-18-REVIEW-4 Z1, 343) */
        }
    }
}

static void take_waits(void)                            /* what waits on the tracks and strips that play their session begins with the clock's new start, as Play has it */
{
    int h;
    for (h = 0; h < FD_NT + 3; h++) {
        fd_play *p = QP(h);
        if (!fol(h) && p->queued != -1)
            p->clip = (int8_t)(p->queued == -2 ? -1 : p->queued), p->queued = -1, p->qoff = 0;
    }
}
void q_retrigger(void)
{
    int t;
    if (!Q.playing) {
        q_play(1);
        return;
    }
    silence();
    g_origin = Q.tick;
    if (g_jat >= 0)
        q_arr_seek16(g_jpos);
    take_waits();
    for (t = 0; t < FD_NT; t++)
        start_head(t, Q.tick);
    for (t = 0; t < 3; t++)                             /* the strips' clips with them, as a track's (review 4); one just stopped lets its locks go */
        sx_start(t, Q.tick);
}

/* From the top (567): the arrangement's playhead to the loop's start while the loop is on, else to bar 1, and what follows it plays from there, part way
 * into an item where the loop begins in one; the clips the sessions play begin again. Not while the session is written into it: its place stays */
void q_from_top(void)
{
    int t;
    if (Q.arec) {
        q_retrigger();
        return;
    }
    g_jat = -1;                                         /* (a jump that waited gives way: 611) */
    if (!Q.playing) {
        Q.apos = P.loop_n ? (int)P.loop_a : 0;
        q_play(1);
        return;
    }
    silence();
    g_origin = Q.tick;
    take_waits();
    q_arr_seek16(P.loop_n ? (int)P.loop_a : 0);
    for (t = 0; t < FD_NT; t++)
        if (!fol(t))
            start_head(t, Q.tick);
    for (t = 0; t < 3; t++)
        if (!fol(FD_NT + t))
            sx_start(t, Q.tick);
}

void q_launch_at(int t, int c, int when)                /* a track's play head, or a strip's at FD_NT + s (274) */
{
    fd_play *p = QP(t);
    if (t >= 0 && t < FD_NT && c >= 0 && q_rec_clip(t) == c && (q_rec_begun(t) || p->queued == c)) {     /* the clip being recorded into launched again: no restart, and a
                                                                     * wait on its track for another clip or a stop withdrawn, so it records on; its own first launch's wait
                                                                     * stays (B1, 392, 396). One not begun whose wait another launch took: launched as any clip is (552) */
        if (p->queued != c)
            p->queued = -1;
        return;
    }
    if (!Q.playing) {
        p->clip = (int8_t)c, p->queued = -1;
        if (t >= FD_NT && c < 0)                        /* (a strip stopped: its locks let go) */
            x_slock_clear(t - FD_NT);
        return;
    }
    p->queued = (int8_t)(c < 0 ? -2 : c), p->qoff = 0;
    p->qtick = when == LAT_ONCE ? Q.tick : when == LAT_BEAT ? quant_beat() : q_quant();
}
/* The strips' clips (docs/mockups/move-screen 34 E, docs/M0-AUDIT.md 230): locks only, played as a track's step clip is,
 * on the same clock and launched on the same ticks; a step that holds locks puts them on its strip until the next one */
/* a strip's held step ends: its modulators' key is let go, wherever the hold ends (its length run out, its clip started again or stopped,
 * a ghost step's locks after it), as a track's note-off lets a track's go (BETA-18-REVIEW-3 W1, docs/M0-AUDIT.md 335) */
static void sx_unhold(int s)
{
    if (SH[s].on)
        mods_key(FD_NT + s, 0, 0);
    SH[s].on = 0;
}
static void sx_head(int s, int64_t at)
{
    fd_play *p = &Q.sx[s];
    const fd_clip *c = p->clip >= 0 ? QC(FD_NT + s, p->clip) : 0;     /* (bounded, as every read of a strip's clip: S4, 314) */
    p->dir = c && c->dir == DIR_REV ? -1 : 1;
    p->pos = p->dir < 0 && c ? c->len - 1 : 0;
    p->next = at, p->t0 = at, p->started = 0;
    p->rep = p->reps = 0, p->cycle = 0, p->passed = 1;  /* (as a track's head_to: its steps are the track's code's, 242) */
    X[FD_NT + s].cur = -1, X[FD_NT + s].pre_valid = 0, X[FD_NT + s].cdir = c ? c->dir : 0;
    Q.sxcur[s] = -1;
}
static void sx_start(int s, int64_t at)
{
    sx_head(s, at);
    memset(SE[s], 0, sizeof SE[s]), sx_unhold(s);
    x_slock_clear(s);
}
/* its clip is to begin at `at`, off ticks in, on the very step whose hold went ahead (812): that hold goes on, or is still to come, and its modulators are not struck
 * twice; whatever else it holds is let go, as at any start. 0: it is not that step */
static int sx_on(int s, int64_t at, int64_t off)
{
    const xt *x = &X[FD_NT + s];
    const int cl = Q.sx[s].clip;
    fd_play q;
    int k, waits = 0;
    if (!x->pre_valid || x->pre_at != at || cl < 0 || x->pre_c != cl || enters(QC(FD_NT + s, cl), off, &q) != x->pre_s - m_clip_start(QC(FD_NT + s, cl)))
        return 0;
    for (k = 0; k < 8; k++)
        if (SE[s][k].used && SE[s][k].step == x->pre_s)
            waits = 1;
        else
            SE[s][k].used = 0;
    if (waits || !x->pre_plays)
        sx_unhold(s), x_slock_clear(s);
    return 1;
}
/* .. `off` ticks into its clip, as start_at a track's (an item on its timeline entered part way: 515): the steps before are passed over, a ghost
 * step's locks taken as they come and the holds of the steps passed dropped */
static void sx_start_at(int s, int64_t at, int64_t off)
{
    fd_play *p = &Q.sx[s];
    const xt w = X[FD_NT + s];
    int guard = WINDS, on;
    off = off < 0 || p->clip < 0 ? 0 : off, on = sx_on(s, at, off);
    if (on)
        sx_head(s, at - off);
    else
        sx_start(s, at - off);
    g_ff = on ? 2 : 1;
    while (p->clip >= 0 && p->next < at && guard--)
        do_step(FD_NT + s);
    g_ff = 0;
    p->t0 = at;
    if (on)
        again_on(FD_NT + s, &w);
    else if (p->next > at)
        ahead(FD_NT + s);
}
/* a project opened or made (review 7): each strip plays its chosen clip, the project's own (ssel, saved), from its start,
 * and nothing of the last project's steps or locks is left on it */
void q_sx_home(void)
{
    int s;
    for (s = 0; s < 3; s++) {
        Q.sx[s].clip = (int8_t)(P.ssel[s] < FD_NC ? P.ssel[s] : 0), Q.sx[s].queued = -1;     /* (a timeline-only clip chosen is for editing: its first session clip, 519) */
        sx_start(s, Q.tick);
    }
}
void q_slaunch(int s, int c, int when) { q_launch_at(FD_NT + s % 3, c, when); }      /* (the track's, 274) */
/* a play head stopped now, the transport running or not: a track's notes end, a strip's (FD_NT + s) holds and locks let go. What a row taken
 * out does to a clip of it that plays (BETA-18-REVIEW-2 R4, docs/M0-AUDIT.md 307). A clip of another row waiting to start still starts at
 * its time: the caller ends a wait that is the row's own (BETA-18-REVIEW-3 V2, docs/M0-AUDIT.md 330) */
void q_stop_now(int h)
{
    fd_play *p = QP(h);
    p->clip = -1;
    if (h < FD_NT)
        q_hush(h), X[h].pre_valid = 0;
    else
        sx_start(h - FD_NT, Q.tick);
}
static void sx_advance(int s, int64_t until)            /* a strip's steps, by the track's step code (242) */
{
    int guard = 64;
    while (Q.sx[s].clip >= 0 && Q.sx[s].next < until && guard--)
        do_step(FD_NT + s);
}
typedef struct { int64_t off; int pitch, vel, len; } fd_out;      /* (a note on its way: see fn_apply) */
static void fn_apply(int t, const fd_clip *c, int s, int rank, int n, int dur, fd_out *o);
/* a strip's on step: when its locks begin (its nudge) and end (its length), as sched times a track's note */
static void ssched(int h, int ci, const fd_clip *c, int s, int64_t at, int early, int both)
{
    const int st = (h - FD_NT) % 3, unit = FD_SPEED_TICKS[c->speed & 7] / FD_SUB;
    fd_out o;
    int i, k;
    for (i = 0; i < c->nn && !g_ff; i++) {              /* (none of a step passed over) */
        const fd_note *n = &c->n[i];
        int64_t on;
        if (n->step != s || (!both && (n->micro < 0) != early))
            continue;
        o.off = (int64_t)n->micro * FD_MICRO, o.pitch = n->pitch, o.vel = n->vel, o.len = n->len * unit;
        if (c->nf)                                      /* the clip's live functions, as a track's note takes them: its start and its hold (280) */
            fn_apply(h, c, s, 0, 1, q_step_ticks(c, s), &o);
        on = at + o.off;
        if (on < Q.tick)
            on = Q.tick;
        for (k = 0; k < 8 && SE[st][k].used; k++)
            ;
        if (k < 8)
            SE[st][k].on = on, SE[st][k].off = on + (o.len < 12 ? 12 : o.len), SE[st][k].step = (int16_t)s, SE[st][k].clip = (int8_t)ci, SE[st][k].used = 1;
        break;                                          /* (one hold a step: a strip's note has no pitch to tell two apart) */
    }
}
static void sx_holds(int s, int64_t until)              /* a strip's holds that begin or end before until */
{
    xt *x = &X[FD_NT + s];
    int k;
    for (k = 0; k < 8; k++)
        if (SE[s][k].used && SE[s][k].on < until) {
            if (x->pre_valid && x->pre_s == SE[s][k].step) {     /* (sent ahead: as a track's early note, fire, 812) */
                fd_play as = Q.sx[s];
                const int on = comes(FD_NT + s, x->pre_at, x->pre_s, &as);
                if (!on) {
                    x->pre_valid = 0, SE[s][k].used = 0;
                    continue;
                }
                if (other_round(x, &as) && !in_round(FD_NT + s, QC(FD_NT + s, SE[s][k].clip), x->pre_s, -1, as.cycle, as.passed)) {
                    SE[s][k].off += x->pre_at - SE[s][k].on, SE[s][k].on = x->pre_at, x->late = 1;     /* (hold_back) */
                    continue;
                }
            }
            x_slocks(s, QC(FD_NT + s, SE[s][k].clip), SE[s][k].step);
            SH[s].until = SE[s][k].off, SH[s].on = 1, SE[s][k].used = 0;
            mods_key(FD_NT + s, 100, 1);                /* (an on step is the strip's note to its modulators: an ENVELOPE runs, an LFO begins again, 248) */
            md_strip_roll(s);                           /* .. and to its random sources: a new number each (248) */
        }
    if (SH[s].on && SH[s].until < until)               /* (ending on this chunk's edge: the next step, there, may take over first) */
        x_slock_clear(s), sx_unhold(s);
}
void q_launch(int t, int c, int now) { q_launch_at(t, c, now ? LAT_ONCE : LAT_BAR); }

/* A clip's FOLLOW (docs/mockups/session/NOTES.md 2): once it has gone round AFTER times since it was launched, what
 * follows it begins on that same tick. Among the track's slots that hold a clip, top to bottom; NEXT past the last is
 * the first. ANY may choose the clip itself, ANY OTHER may not. A launch by hand, a scene or a stop already waiting
 * ends the count. Not while the arrangement plays: the timeline chooses its clips */
static int holds(int t, int c) { return QC(t, c)->used && !m_clip_empty(QC(t, c)); }
static int64_t fol_at(int t)                            /* when its FOLLOW comes; -1: none does */
{
    const fd_play *p = QP(t);
    const fd_clip *c;
    if (fol(t) || p->clip < 0 || p->clip >= FD_NC || p->queued != -1)     /* (one that follows its arrangement: 517) */
        return -1;
    c = QC(t, p->clip);
    return c->fol == CF_NONE || c->fol >= CF_N ? -1 : p->t0 + (int64_t)(c->after < 1 ? 1 : c->after) * q_loop_ticks(c);
}
enum { FT_ON = -3, FT_LUCK = -4 };
static int fol_to(int t, int luck)                      /* what it brings: a slot, -2 a stop, FT_ON it plays on; FT_LUCK: chance says, and is not asked (luck 0) */
{
    const fd_play *p = QP(t);
    const fd_clip *c = QC(t, p->clip);
    int k, n = 0, list[FD_NC], me = -1, to = -2;
    for (k = 0; k < FD_NC; k++)
        if (holds(t, k)) {
            if (k == p->clip) me = n;
            list[n++] = k;
        }
    switch (c->fol) {
    case CF_STOP: to = -2; break;
    case CF_AGAIN: to = p->clip; break;
    case CF_NEXT: to = n ? (me < 0 ? list[0] : list[(me + 1) % n]) : -2; break;
    case CF_PREV: to = n ? (me < 0 ? list[n - 1] : list[(me + n - 1) % n]) : -2; break;
    case CF_FIRST: to = n ? list[0] : -2; break;
    case CF_LAST: to = n ? list[n - 1] : -2; break;
    case CF_ANY: to = !n ? -2 : n == 1 && !luck ? list[0] : !luck ? FT_LUCK : list[rnd() % (uint32_t)n]; break;
    default:                                            /* ANY OTHER: none other, and it plays on, counting again */
        if (n - (me >= 0) <= 0) return FT_ON;
        if (!luck) return n - (me >= 0) == 1 ? list[me == 0] : FT_LUCK;
        k = (int)(rnd() % (uint32_t)(n - (me >= 0)));
        to = list[me >= 0 && k >= me ? k + 1 : k];
        break;
    }
    return to;
}
static void follow(int t, int64_t until)                /* (a strip's too, at FD_NT + s: its clips among its own, 274) */
{
    fd_play *p = QP(t);
    const int64_t at = fol_at(t);
    int to;
    if (at < 0 || at >= until)
        return;
    to = fol_to(t, 1);
    if (to == FT_ON)
        p->t0 = at;
    else
        p->queued = (int8_t)to, p->qtick = at, p->qoff = 0;
}

int q_step(int t)
{
    const fd_play *p = &Q.tr[t < FD_NT ? t : 0];
    if (t >= FD_NT)                                     /* a strip's, as its lane owner's address (255) */
        return t < FD_NT + 3 && Q.playing && Q.sx[t - FD_NT].clip >= 0 ? Q.sxcur[t - FD_NT] : -1;
    if (!Q.playing || p->clip < 0 || !p->started)
        return -1;
    return seq_of(t)->step ? seq_of(t)->step(t) : -1;
}
static int step_now(int t) { return X[t].cur; }

int q_page(int t)
{
    const int s = q_step(t);
    return s < 0 ? -1 : s / 16;
}

/* ------------------------------------------------------------------ a step */
static int passes(int t, const fd_trig *g)
{
    const fd_play *p = QP(t);
    int ok = 1;
    if (g->flags & TF_MUTE)
        return 0;
    if (g->cond >= CD_FILL) {
        switch (g->cond) {
        case CD_FILL: ok = Q.fill; break;
        case CD_NFILL: ok = !Q.fill; break;
        case CD_PRE: ok = p->passed; break;
        case CD_NPRE: ok = !p->passed; break;
        case CD_NEI: ok = t > 0 ? QP(t - 1)->passed : 1; break;      /* (a strip's neighbour: the play head before it, the last track for return A) */
        case CD_NNEI: ok = t > 0 ? !QP(t - 1)->passed : 0; break;
        case CD_1ST: ok = (g_cyc >= 0 ? (uint32_t)g_cyc : p->cycle) == 0; break;
        default: ok = (g_cyc >= 0 ? (uint32_t)g_cyc : p->cycle) != 0; break;
        }
    } else if (g->cond > 0) {
        int a, b, k = 1, found = 0;
        for (b = 2; b <= 8 && !found; b++)
            for (a = 1; a <= b; a++, k++)
                if (k == g->cond) {
                    ok = (int)((g_cyc >= 0 ? (uint32_t)g_cyc : p->cycle) % (uint32_t)b) == a - 1;
                    found = 1;
                    break;
                }
    }
    if (ok && g->chance < 100 && !FARING(t))            /* (a look ahead: as if it fell well) */
        ok = (int)(rnd() % 100u) < g->chance;
    return ok;
}

static void wrap(fd_play *p, int n, int pend)
{
    if (p->pos >= n) {
        if (pend) p->dir = -1, p->pos = n > 1 ? n - 2 : 0;
        else p->pos %= n;
        p->cycle++;
    } else if (p->pos < 0) {
        if (pend) p->dir = 1, p->pos = n > 1 ? 1 : 0;
        else p->pos = ((p->pos % n) + n) % n;
        p->cycle++;
    }
}

static void move(fd_play *p, const fd_clip *c, int by)
{
    const int n = c->len, a = m_clip_start(c);
    int guard = 4;
    if (c->dir == DIR_RND && by == 1)
        p->pos = (int)(rnd() % (uint32_t)n);
    else {
        p->pos += p->dir * by;
        wrap(p, n, c->dir == DIR_PEND);
    }
    while (guard-- && m_dead(c, a + p->pos)) {          /* a triplet page's fourth steps are not there */
        p->pos += p->dir;
        wrap(p, n, c->dir == DIR_PEND);
    }
}

/* A note on its way to being played, as the clip's live functions leave it: how far from its step's start it sounds
 * (in ticks; under 0 only by its own micro timing, since nothing can be moved back before now), and what it sounds as.
 * rank is the note's place in its chord from the lowest, of n. */
static int g_look;                                      /* (looking at a note still to come: without HUMAN, whose luck is not drawn yet) */
static void fn_apply(int t, const fd_clip *c, int s, int rank, int n, int dur, fd_out *o)
{
    int i;
    for (i = 0; i < c->nf; i++) {
        const fd_fn *f = &c->fn[i];
        const int a = f->amt;
        if (f->off)
            continue;
        switch (f->kind) {
        case LF_QUANT: o->off = o->off * (100 - a) / 100; break;
        case LF_STRUM: o->off += (int64_t)(a < 0 ? n - 1 - rank : rank) * (a < 0 ? -a : a) * dur / 200; break;
        case LF_HUMAN:
            if (g_look)
                break;
            o->off += (int64_t)(rnd() % 1000u) * a * dur / 400000;
            o->vel += ((int)(rnd() % 201u) - 100) * a * 30 / 10000;
            break;
        case LF_SWING: if (s & 1) o->off += (int64_t)a * dur / 300; break;
        case LF_TRANS: if (t < FD_NT && P.t[t].type != TY_KIT) o->pitch += a; break;     /* (a strip has none: 280) */
        case LF_VEL: o->vel = o->vel * (100 + a) / 100; break;
        case LF_LEN: o->len = (int)((int64_t)o->len * a / 100); break;
        default: break;
        }
    }
    o->pitch = o->pitch < 0 ? 0 : o->pitch > 127 ? 127 : o->pitch;
    o->vel = o->vel < 1 ? 1 : o->vel > 127 ? 127 : o->vel;
    o->len = o->len < 12 ? 12 : o->len;
}

/* A kit under LANES (the owner, audits 183 and 184, as the Deluge does it): pads on one step whose own chances add to
 * exactly 100 share one draw, and exactly one of them plays, as often as its chance; every other pad has its own luck.
 * Only where one set of them adds to 100: where more than one could (two pairs, or a pad that could be in either of
 * two), each has its own luck, which the owner has not yet answered. A pad on the step's values, on a lane of its own
 * playhead, or at a chance of 0 or 100 (never, or always, whatever the draw) is in no set. Drawn once a visit of the
 * step: pr_pick, the note that plays, or -1 */
static int own_vals(const fd_track *k, const fd_clip *c, const fd_note *n)
{
    const fd_trig *g = &c->t[n->step];
    if (n->pitch >= 36 && n->pitch < 36 + FD_NLANE && m_lane_own(k, c, n->pitch - 36))
        return 0;
    return !(NOTE_CHANCE(n) == g->chance && n->cond == g->cond && NOTE_RATCH(n) == g->ratch);
}
static int seq_share_set(const fd_track *k, const fd_clip *c, int s, int16_t *set, int *nset)      /* how many sets add to 100 (0, 1, or 2 for more); set, nset: the one */
{
    int i, m = 0, w[FD_CHORD], found = 0, j;
    uint32_t sub, one = 0;
    for (i = 0; i < c->nn && m < FD_CHORD; i++)
        if (c->n[i].step == s && own_vals(k, c, &c->n[i]) && NOTE_CHANCE(&c->n[i]) > 0 && NOTE_CHANCE(&c->n[i]) < 100)
            w[m++] = i;
    for (sub = 1; sub < 1u << m && found < 2; sub++) {
        int sum = 0, n = 0;
        for (j = 0; j < m; j++)
            if (sub >> j & 1)
                sum += NOTE_CHANCE(&c->n[w[j]]), n++;
        if (n >= 2 && sum == 100)
            found++, one = sub;
    }
    if (set && nset) {
        *nset = 0;
        for (j = 0; found == 1 && j < m; j++)
            if (one >> j & 1)
                set[(*nset)++] = (int16_t)w[j];
    }
    return found;
}
static void pair_draw(int t, const fd_clip *c, int s)
{
    int j, r, acc = 0;
    X[t].pr_s = -1;
    if (!m_lanes_own(&P.t[t]) || seq_share_set(&P.t[t], c, s, X[t].pr_set, &X[t].pr_n) != 1)
        return;
    X[t].pr_s = s, X[t].pr_pick = -1;
    r = (int)(rnd() % 100u);
    for (j = 0; j < X[t].pr_n && X[t].pr_pick < 0; j++)       /* the set's notes in order, each its chance's share of the hundred */
        if (r < (acc += NOTE_CHANCE(&c->n[X[t].pr_set[j]])))
            X[t].pr_pick = X[t].pr_set[j];
}
static int in_share(int t, int s, int i)
{
    int j;
    if (X[t].pr_s != s)
        return 0;
    for (j = 0; j < X[t].pr_n; j++)
        if (X[t].pr_set[j] == i)
            return 1;
    return 0;
}

/* TO NEXT (docs/M0-AUDIT.md 809): where the chord of the step at hand goes, worked out as it is played, by the clip as it is then. The next step with
 * notes, the way the playhead runs now; RANDOM's as if it ran forward; round the loop, itself where there is no other. i: a note's place in the
 * clip's list. 0: it is not among them */
typedef struct { int n, m, step, at[FD_CHORD]; uint8_t wp[FD_CHORD], pitch[FD_CHORD], w[FD_CHORD]; int64_t land[FD_CHORD]; } goes;
static void goes_look(int t, const fd_clip *c, int s, int64_t at, int dur, goes *g)
{
    const int a = m_clip_start(c), n = c->len;
    uint8_t has[256 / 8] = { 0 }, from[FD_CHORD];
    int i, k, ib[FD_CHORD];
    fd_play q = Q.tr[t];
    memset(g, 0, sizeof *g);
    for (i = 0; i < c->nn; i++)
        has[(c->n[i].step & 255) >> 3] |= (uint8_t)(1u << (c->n[i].step & 7));
    q.pos = s - a, q.dir = c->dir == DIR_RND || !q.dir ? 1 : q.dir;
    for (k = 1; k <= 2 * n; k++) {
        int guard = 4;
        do {
            q.pos += q.dir;
            wrap(&q, n, c->dir == DIR_PEND);
        } while (guard-- && m_dead(c, a + q.pos));
        if (has[(a + q.pos) >> 3] >> ((a + q.pos) & 7) & 1)
            break;
    }
    if (k > 2 * n)
        return;
    g->step = a + q.pos;
    g->n = m_step_chord(c, s, g->at), g->m = m_step_chord(c, g->step, ib);
    g_look = 1;
    for (i = 0; i < g->n; i++) {
        fd_out o = { 0, c->n[g->at[i]].pitch, 100, 24 };
        fn_apply(t, c, s, i, g->n, dur, &o);
        from[i] = (uint8_t)o.pitch;
    }
    for (i = 0; i < g->m; i++) {
        fd_out o = { (int64_t)c->n[ib[i]].micro * FD_MICRO, c->n[ib[i]].pitch, 100, 24 };
        fn_apply(t, c, g->step, i, g->m, dur, &o);
        g->wp[i] = c->n[ib[i]].pitch, g->pitch[i] = (uint8_t)o.pitch, g->land[i] = at + (int64_t)k * dur + o.off;
    }
    g_look = 0;
    m_sh_pairs(from, g->n, g->pitch, g->m, g->w);
}

/* step s of clip ci, which begins at `at`, is the one a hand has just recorded for: that very one, wherever the head was put meanwhile (812) */
static int by_hand(int t, int ci, int s, int64_t at) { return X[t].skip == s && X[t].skip_at == at && X[t].skip_c == ci; }
/* the notes of step s that belong to this visit: early ones (micro < 0) when early, the rest when not */
static const xt *g_sent;                                /* (only the early notes that were not sent ahead in that round: do_step) */
static void sched(int t, int ci, const fd_clip *c, int s, int64_t at, int early, int both)
{
    const fd_trig *g = &c->t[s];
    const int dur = q_step_ticks(c, s), unit = FD_SPEED_TICKS[c->speed & 7] / FD_SUB, own = m_lanes_own(&P.t[t]);
    const int sratch = g->ratch < 1 ? 1 : g->ratch;
    int i, r, ratch, shapes = -1;
    goes go;
    if (((P.t[t].off & OFF_SEQ) && !BAKING(t)) || g_ff)        /* the track's sequencer is switched off: its clips run on, unheard (and a clip wound on to where the song is) */
        return;
    for (i = 0; i < c->nn; i++) {
        const fd_note *n = &c->n[i];
        fd_out o;
        int64_t on;
        int len;
        if (n->step != s || (!both && (n->micro < 0) != early))
            continue;
        if (n->pitch >= 36 && n->pitch < 36 + FD_NLANE && m_lane_own(&P.t[t], c, n->pitch - 36))
            continue;                                   /* its lane plays it, on its own playhead */
        if (g_sent && in_round(t, c, s, n->pitch, g_sent->pre_cy, g_sent->pre_ps))
            continue;
        if (by_hand(t, ci, s, at)) {                    /* just recorded by hand: already sounding */
            int k, held = X[t].skm[(n->pitch & 127) >> 5] >> (n->pitch & 31) & 1;     /* (let go already, or held still) */
            for (k = 0; k < 8; k++)
                held |= R[k].on && R[k].t == t && R[k].pitch == n->pitch;
            if (held)
                continue;
        }
        ratch = sratch;
        if (own) {                                      /* a kit under LANES: the pad's own chance and condition, and its ratchet */
            if (NOTE_CHANCE(n) == g->chance && n->cond == g->cond && NOTE_RATCH(n) == g->ratch) {
                if (!X[t].step_plays)                   /* the step's own: it falls with the step, one draw for them, as an old project's did */
                    continue;
            } else {
                fd_trig nt = *g;
                const int pair = in_share(t, s, i);
                nt.chance = (uint8_t)(pair ? 100 : NOTE_CHANCE(n)), nt.cond = n->cond;
                if ((pair && i != X[t].pr_pick) || !passes(t, &nt))     /* one of a pair: the one drawn, by its condition */
                    continue;
                ratch = NOTE_RATCH(n);
            }
        } else if (!X[t].step_plays)
            continue;
        o.off = (int64_t)n->micro * FD_MICRO, o.pitch = n->pitch, o.vel = n->vel, o.len = n->len * unit;
        if (c->nf) {                                    /* the clip's live functions */
            int k, rank = 0, cn = 0;
            for (k = 0; k < c->nn; k++)
                if (c->n[k].step == s)
                    cn++, rank += c->n[k].pitch < n->pitch || (c->n[k].pitch == n->pitch && k < i);
            fn_apply(t, c, s, rank, cn, dur, &o);
        }
        on = at + o.off;
        if (on < Q.tick && !(BAKING(t) && !g_bake.far))  /* (a bake writes it down where it belongs, before its first step: a nudge again) */
            on = Q.tick;
        len = o.len;
        for (r = 0; r < ratch; r++) {
            const int rl = ratch > 1 && len > dur / ratch * 3 / 4 ? dur / ratch * 3 / 4 : len;
            ev_t e = { .tick = on + (int64_t)r * dur / ratch, .len = rl < 12 ? 12 : rl, .step = (int16_t)s, .type = 1, .track = (int8_t)t, .clip = (int8_t)ci, .pitch = (uint8_t)o.pitch, .vel = (uint8_t)o.vel,
                       .slide = (g->flags & TF_SLIDE) != 0, .fl = (uint8_t)((r ? 0 : EF_HEAD) | (early ? EF_EARLY : 0)), .wp = n->pitch, .grid = at };
            if (m_shaped(n)) {
                const fd_shape h = m_shape_of(n);
                if (shapes < 0)
                    shapes = (!BAKING(t) || FARING(t)) && !g_fx.on && m_shape_has(&P.t[t]) != SHH_NONE, go.n = -1;
                if (shapes && m_sh_heard(&h))
                    e.fl |= EF_SHAPE;
                if (shapes && h.n && r == ratch - 1) {  /* (its last hit's) */
                    int k;
                    if (go.n < 0)
                        goes_look(t, c, s, at, dur, &go);
                    for (k = 0; k < go.n && go.m; k++)
                        if (go.at[k] == i && go.land[go.w[k]] >= e.tick + 12)
                            e.fl |= EF_NEXT, e.ts = (int16_t)go.step, e.tw = go.wp[go.w[k]], e.to = go.pitch[go.w[k]], e.land = go.land[go.w[k]];
                }
            }
            emit(e);
        }
    }
}

/* A kit's lanes that go their own way. Each steps through its own length at its own rate, whatever the clip's playhead
 * is doing, so lanes of different lengths drift against each other. A step's chance and ratchet are the clip step's of
 * the same number; its condition, function and micro timing are not followed here. */
static void lanes_run(int t, int64_t until)
{
    const fd_play *p = &Q.tr[t];
    const fd_clip *c = &P.t[t].clip[p->clip];
    int l, i, r;
    for (l = 0; l < FD_NLANE; l++) {
        int len, dur, dm, guard = g_ff ? WINDS : 64;    /* (wound on to where the song is: all of it, or what is left would be struck at once, 812) */
        if (!m_lane_own(&P.t[t], c, l)) {               /* it follows the clip: ready to start in step if it is set free */
            LN[t][l].next = p->next, LN[t][l].pos = 0, LN[t][l].last = -1;
            continue;
        }
        len = m_lane_len(c, l), dur = FD_SPEED_TICKS[m_lane_speed(c, l)], dm = m_lane_dir(c, l);
        if (g_ff && dm != DIR_RND) {                    /* whole rounds at once, all but the last: each leaves the pad where it was (it takes as long as the item is far in otherwise, 812) */
            const int64_t round = (int64_t)dur * (dm == DIR_PEND && len > 1 ? 2 * len - 2 : len), n = (until - LN[t][l].next) / round - 1;
            if (n > 0)
                LN[t][l].next += n * round, LN[t][l].cyc += (uint32_t)(dm == DIR_REV && len > 1 ? 2 * n : n);
        }
        while (LN[t][l].next < until && guard--) {
            int s = LN[t][l].pos;
            const fd_trig *g;
            if (s >= len || s < 0)
                s = LN[t][l].pos = 0;
            g = &c->t[s];
            if ((!(P.t[t].off & OFF_SEQ) || BAKING(t)) && !g_ff) {
                for (i = 0; i < c->nn; i++) {
                    const fd_note *n = &c->n[i];
                    fd_trig nt = *g;
                    fd_out o;
                    int nl, ratch, ok;
                    if (n->step != s || n->pitch != 36 + l)
                        continue;
                    nt.chance = (uint8_t)NOTE_CHANCE(n), nt.cond = n->cond, nt.flags = 0;
                    g_cyc = (int)LN[t][l].cyc, ok = passes(t, &nt), g_cyc = -1;
                    if (!ok)
                        continue;
                    ratch = NOTE_RATCH(n);
                    o.off = 0, o.pitch = n->pitch, o.vel = n->vel, o.len = n->len * (dur / FD_SUB);
                    if (c->nf)
                        fn_apply(t, c, s, 0, 1, dur, &o);
                    nl = o.len;
                    for (r = 0; r < ratch; r++) {
                        const int64_t on = LN[t][l].next + o.off + (int64_t)r * dur / ratch;
                        const int rl = ratch > 1 && nl > dur / ratch * 3 / 4 ? dur / ratch * 3 / 4 : nl;
                        q_emit(t, on < Q.tick ? Q.tick : on, p->clip, s, o.pitch, o.vel, rl < 12 ? 12 : rl, 0);
                    }
                }
            }
            LN[t][l].last = s;
            if (dm == DIR_RND)
                LN[t][l].pos = (int)(rnd() % (uint32_t)len);
            else if (dm == DIR_PEND && len > 1) {
                LN[t][l].pos += LN[t][l].dir;
                if (LN[t][l].pos >= len)
                    LN[t][l].pos = len - 2, LN[t][l].dir = -1;
                else if (LN[t][l].pos < 0)
                    LN[t][l].pos = 1, LN[t][l].dir = 1;
            } else {
                LN[t][l].dir = dm == DIR_REV ? -1 : 1;
                LN[t][l].pos = (LN[t][l].pos + LN[t][l].dir + len) % len;
            }
            LN[t][l].cyc += LN[t][l].pos == 0 || (dm == DIR_REV && LN[t][l].pos == len - 1);      /* (round once more) */
            LN[t][l].next += dur;
        }
    }
}

static void ssched(int h, int ci, const fd_clip *c, int s, int64_t at, int early, int both);
/* whether that note of step s plays in that round by its condition: the step's, or its own on a kit under LANES (its chance aside, which is drawn once) */
static int in_round(int t, const fd_clip *c, int s, int pitch, uint32_t cycle, int passed)
{
    fd_play *p = QP(t), was = *p;
    fd_trig g = c->t[s];
    int i, ok;
    for (i = 0; pitch >= 0 && t < FD_NT && i < c->nn && m_lanes_own(&P.t[t]); i++)
        if (c->n[i].step == s && c->n[i].pitch == pitch)
            g.cond = c->n[i].cond;
    g.chance = 100, p->cycle = cycle, p->passed = passed;
    ok = passes(t, &g);
    *p = was;
    return ok;
}
static int64_t g_bakeend = INT64_MAX;                   /* (a bake's end) */
/* the step a clip begins on where it is entered off ticks in (start_at), counted from its first, and q: its head there. -1: in the middle of a step, or its functions
 * or its dice will say */
static int enters(const fd_clip *c, int64_t off, fd_play *q)
{
    const int st = q_step_ticks(c, 0), a = m_clip_start(c), len = c->len < 1 ? 1 : c->len;
    int n = (int)(off / st), i;
    memset(q, 0, sizeof *q);
    q->dir = c->dir == DIR_REV ? -1 : 1, q->pos = q->dir < 0 ? len - 1 : 0, q->passed = 1;
    if (off % st || (n && c->dir == DIR_RND))
        return -1;
    q->pos = live_step(c, q->pos) - a;
    for (i = 0; n && i < len; i++)
        if (c->t[a + i].func != FN_NONE)
            return -1;
    if (n && c->dir == DIR_FWD) {
        const int live = (int)(q_loop_ticks(c) / st);
        q->cycle = (uint32_t)(n / live), n %= live;
    }
    while (n-- > 0)
        move(q, c, 1);
    return q->pos;
}
/* Whether step s, that the playhead comes to at tick `at`, will be played then, as far as is known now: 0 no (a stop, another clip, the same one from elsewhere), 1 the clip goes on,
 * 2 it begins again there on that very step (as: its head then). Early notes are sent ahead only if it will, and asked about again as each is due: a launch may have come */
static int comes(int t, int64_t at, int s, fd_play *as)
{
    const fd_play *p = QP(t);
    const fd_clip *c;
    fd_play q;
    int64_t off = 0, when = -1, f;
    int to = p->clip, n;
    if (p->clip < 0)
        return 0;
    if (t < FD_NT && ((BAKING(t) && !g_bake.far) || g_fx.on))
        return at < g_bakeend;
    c = QC(t, p->clip);
    if (p->queued != -1 && p->qtick <= at)
        to = p->queued, off = p->qoff, when = p->qtick;
    else if (fol(t)) {                                  /* the timeline's sixteenths up to there, and the jump that waits, as q_process and arr_now will have them */
        const fd_tline *tl = m_tl(&P, t);
        int64_t nx = g_anext, jat = g_jat;
        int pos = Q.apos, i;
        for (;;) {
            const int jump = jat >= 0 && jat <= nx;
            const int64_t tk = jump ? jat : nx;
            int force = jump;
            if (tk > at)
                break;
            nx = tk + FD_STEP, pos++;
            if (jump)
                pos = g_jpos, jat = -1;
            else if (P.loop_n && pos == (int)(P.loop_a + P.loop_n))
                pos = (int)P.loop_a, force = 1;
            i = rc_tl(t) ? -1 : m_arr_at(tl, pos), n = i < 0 ? -2 : tl->arr[i].clip;
            if (force || n != to || (i >= 0 && (int)tl->arr[i].at == pos))
                to = n, when = tk, off = i < 0 ? 0 : (int64_t)(pos - (int)tl->arr[i].at + tl->arr[i].off) * FD_STEP;
        }
    } else if ((f = fol_at(t)) >= 0 && f <= at && (n = fol_to(t, 0)) != FT_ON)
        to = n, when = f;
    if (when < 0)
        return live_step(c, p->pos >= c->len ? 0 : p->pos) == s;      /* (0: its loop was changed since) */
    if (to != p->clip || enters(c, off + at - when, &q) != s - m_clip_start(c))
        return 0;
    if (as)
        as->cycle = q.cycle, as->passed = off + at - when ? as->passed : 1;
    return 2;
}
/* the next step's early notes are due before it: decide it now and send them ahead */
static void ahead(int t)
{
    fd_play *p = QP(t), was = *p, as = *p;
    const int tk = t < FD_NT, ns = p->clip < 0 ? 0 : m_clip_start(QC(t, p->clip)) + p->pos;
    fd_clip *c = p->clip < 0 ? 0 : QC(t, p->clip);
    int i, early = 0;
    for (i = 0; c && i < c->nn && !early; i++)
        early = c->n[i].step == ns && c->n[i].micro < 0;
    if (!early || !comes(t, p->next, ns, &as))
        return;
    *p = as;                                            /* (its clip may begin again there: its conditions are asked as they will be) */
    X[t].pre_valid = 1, X[t].pre_at = p->next, X[t].pre_s = ns, X[t].pre_c = p->clip, X[t].pre_cy = p->cycle, X[t].pre_ps = p->passed, X[t].late = 0;
    X[t].pre_plays = passes(t, &c->t[ns]);
    X[t].step_plays = X[t].pre_plays;
    if (!tk) {                                          /* (a strip's early step: its hold, ahead) */
        if (X[t].pre_plays)
            ssched(t, p->clip, c, ns, p->next, 1, 0);
    } else {
        pair_draw(t, c, ns);
        if (X[t].pre_plays || m_lanes_own(&P.t[t]))
            sched(t, p->clip, c, ns, p->next, 1, 0);
    }
    *p = was;
}
static void do_step(int t)
{
    fd_play *p = QP(t);
    fd_clip *c = QC(t, p->clip);
    const int tk = t < FD_NT;                           /* a track's play head, or a strip's (242) */
    const int a = m_clip_start(c), n = c->len;
    const int64_t at = p->next;
    const fd_trig *g;
    int s, dur, plays, fn, amt, guard = 4;
    xt sent;
    sent.pre_valid = 0;
    if (X[t].cdir != c->dir) {                          /* the clip's direction was changed while it plays */
        X[t].cdir = c->dir;
        p->dir = c->dir == DIR_REV ? -1 : 1;
    }
    if (p->pos >= n || p->pos < 0)
        p->pos = 0;
    while (guard-- && m_dead(c, a + p->pos))
        p->pos = (p->pos + 1) % n;
    if (tk && !p->pos && P.t[t].type == TY_SYNTH && P.t[t].engine == EN_STRUM && !FARING(t))
        st_top(t);                                      /* STRUM: a step's chord held to here ends with the pass (strum.c) */
    s = a + p->pos;
    if (X[t].pre_valid && X[t].pre_s != s) {            /* (its loop was changed since its early notes were sent ahead: another step comes) */
        X[t].pre_valid = 0;
        if (tk && !BAKING(t))
            unsend(t, at);
    }
    if (X[t].pre_valid && other_round(&X[t], p)) {      /* its early notes were asked in another round: what was sent then is not struck again, the rest goes by the round it is */
        const int was = in_round(t, c, s, -1, X[t].pre_cy, X[t].pre_ps), own = tk && m_lanes_own(&P.t[t]);
        if (!was && !own)
            X[t].pre_valid = 0;                         /* (it was not to play: it is asked now) */
        else
            X[t].pre_plays = in_round(t, c, s, -1, p->cycle, p->passed) && (X[t].pre_plays || !was);
        if (own)
            sent = X[t];
        if (tk && !BAKING(t))
            wrong_round(t, at, -1, p->cycle, p->passed);
    }
    if (X[t].late && !g_ff && !BAKING(t)) {              /* (held back to here: hold_back, sx_holds) */
        X[t].late = 0;
        if (tk)
            wrong_round(t, at, -1, p->cycle, p->passed);
        else if (!in_round(t, c, s, -1, p->cycle, p->passed))
            for (dur = 0; dur < 8; dur++)
                if (SE[t - FD_NT][dur].step == s)
                    SE[t - FD_NT][dur].used = 0;
    }
    g = &c->t[s];
    dur = q_step_ticks(c, s);
    plays = X[t].pre_valid ? X[t].pre_plays : passes(t, g);
    X[t].step_plays = plays;
    if (tk && !X[t].pre_valid)
        pair_draw(t, c, s);
    if (tk && !plays && m_lanes_own(&P.t[t]))           /* a kit under LANES: a pad with values of its own asks them itself (sched) */
        sched(t, p->clip, c, s, at, 0, !X[t].pre_valid);
    if (!tk) {                                          /* a strip: its step's locks held for its length, or a ghost step's for its step (242) */
        Q.sxcur[t - FD_NT] = s;
        if (plays) {
            ssched(t, p->clip, c, s, at, 0, !X[t].pre_valid);
            if (g_ff < 2 && m_step_locks(c, s) && !m_step_notes(c, s, 0))
                x_slocks(t - FD_NT, c, s), sx_unhold(t - FD_NT);     /* (held till the next step that locks, as a track's ghost step) */
        }
    } else if (plays) {
        sched(t, p->clip, c, s, at, 0, !X[t].pre_valid);
        if (m_step_locks(c, s) && !BAKING(t)) {         /* locks and no note: a ghost step. On a kit each pad is asked by itself: a step may hold another pad's note */
            if (!m_step_notes(c, s, 0))
                d_trigless(t, c, s), x_locks(t, c, s);
            else if (P.t[t].type == TY_KIT)
                d_trigless(t, c, s);
        }
    }
    if (sent.pre_valid)                                 /* (a kit's pads, each by its own condition) */
        g_sent = &sent, sched(t, p->clip, c, s, at, 1, 0), g_sent = 0;
    if (tk && by_hand(t, p->clip, s, at))
        X[t].skip = -1;
    X[t].pre_valid = 0;
    X[t].cur = s, X[t].cur_t = at, X[t].dur = dur;
    p->passed = (uint8_t)plays, p->started = 1;
    /* where the playhead goes from here */
    fn = g->func, amt = g->amt;
    if (p->rep > 0)
        p->rep--, p->reps++;
    else if (p->reps > 0) {
        p->reps = 0;
        move(p, c, 1);
    } else if (plays && fn != FN_NONE) {
        const int mag = amt < 0 ? -amt : amt;
        if (fn == FN_RNDFN) {
            static const uint8_t PICK[8] = { FN_RESTART, FN_REVERSE, FN_FLIP, FN_RANDOM, FN_LEAP, FN_JUMP, FN_JUMPPG, FN_REPEAT };
            fn = PICK[rnd() & 7];
        }
        switch (fn) {
        case FN_RESTART: p->pos = 0, p->cycle++; break;
        case FN_REVERSE: p->dir = -1; move(p, c, 1); break;
        case FN_FORWARD: p->dir = 1; move(p, c, 1); break;
        case FN_FLIP: p->dir = -p->dir; move(p, c, 1); break;
        case FN_RANDOM: p->pos = (int)(rnd() % (uint32_t)n); break;
        case FN_LEAP:
            if (amt >= 0) move(p, c, amt + 1);
            else { p->pos -= p->dir * mag; wrap(p, n, 0); }
            break;
        case FN_JUMP: {
            const int to = ((mag ? mag : 1) - 1) % n;
            p->pos = to == p->pos ? 0 : to;
            break;
        }
        case FN_JUMPPG: p->pos = (((mag ? mag : 1) - 1) % ((n + 15) / 16)) * 16; break;
        case FN_REPEAT: p->rep = (mag ? mag : 1) - 1, p->reps = 1; break;
        default: move(p, c, 1); break;
        }
        /* A function that sends the playhead to the step it is on would hold it there for good: RESTART on the first
         * step, a JUMP or a JUMP PG to where it stands (seen from the page's dice: one roll of the FN row in thirteen
         * froze the clip on one step, docs/M0-AUDIT.md 162). Such a step plays and the playhead goes on. */
        if ((fn == FN_RESTART || fn == FN_JUMP || fn == FN_JUMPPG) && a + p->pos == s && n > 1)
            move(p, c, 1);
        guard = 4;
        while (guard-- && m_dead(c, a + p->pos))
            p->pos = (p->pos + 1) % n;
    } else
        move(p, c, 1);
    p->next = at + dur;
    if (!g_ff)                                          /* (not while it is wound on: the step it begins on has all its notes yet to play) */
        ahead(t);
}

/* STEP and LANES as the host sees them. A call moves the playhead at most 64 steps, and a lane at most 64 of its
 * own, however short the steps: the work is bounded whatever the clip holds. */
static void step_advance(int t, int64_t until, int frames)
{
    int guard = 64;
    (void)frames;
    while (Q.tr[t].next < until && guard--)
        do_step(t);
}
static void lanes_advance(int t, int64_t until, int frames)
{
    if (P.t[t].type == TY_KIT)
        lanes_run(t, until);                            /* before the clip's own step moves its next on */
    step_advance(t, until, frames);
}
/* An audio track. No notes: the host itself is its sequencer. For each stretch it tells LOOP where the clock will be
 * at the stretch's end, counted from the clip's launch, and LOOP reads the clip's sound from there (dsp.c). Nothing
 * is told while the track is switched off or not heard, and then LOOP lets its sound down. */
static int64_t AU0[FD_NT];
static void audio_launch(int t, int64_t at) { AU0[t] = at; }
static void audio_advance(int t, int64_t until, int frames)
{
    fd_play *p = &Q.tr[t];
    const fd_clip *c = &P.t[t].clip[p->clip];
    const int64_t unit = FD_SPEED_TICKS[c->speed & 7], loop = (int64_t)c->len * unit;
    const double end = (double)(until - AU0[t]) + Q.frac;
    if (end <= 0 || loop <= 0)
        return;
    p->started = 1;
    p->pos = (int)(((until - AU0[t]) % loop) / unit);
    X[t].cur = m_clip_start(c) + p->pos;
    if (!(P.t[t].off & OFF_SEQ) && q_plays(t))
        d_loop_drive(t, p->clip, end, (double)P.bpm * (FD_STEP * 4) / 60.0 / FD_SR, frames);
}
const fd_seqops Q_AUDIO = { audio_launch, audio_advance, step_now };
const fd_seqops Q_STEP = { 0, step_advance, step_now };
const fd_seqops Q_LANES = { 0, lanes_advance, step_now };

/* a step that was landed on (809): when it began, and how many of its notes came so. With all of them it is a step that strikes nothing, and its locks
 * on the instrument come as such a step gives them */
static struct { int64_t grid; int16_t step; int8_t clip; uint8_t n; } LD[FD_NT];
static gl_note gl_of(const ev_t *e)
{
    const int64_t at = e->type == 2 && e->fl ? e->grid : e->tick;       /* (one struck again is as far in its length as it was) */
    return (gl_note){ at, e->land, (int32_t)(e->tick - at) + e->len, e->step, e->ts, e->clip, e->pitch, e->wp, e->tw, e->to, (uint8_t)((e->fl & EF_NEXT) && e->land >= e->tick + 12), (e->fl & EF_OWN) != 0, e->vel };
}
static rx_note rx_of(const ev_t *e, const gl_note *n)
{
    return (rx_note){ n->tick, n->next ? (int32_t)(n->land - n->tick) : n->len, e->step, e->clip, e->pitch, e->vel ? e->vel : 1, 0, e->fl, e->wp, e->tw, e->to, e->ts, e->land };
}
static int landed_on(const ev_t *e) { return LD[e->track].n && LD[e->track].grid == e->grid && LD[e->track].step == e->step && LD[e->track].clip == e->clip; }
static void landed(const ev_t *e)
{
    const int t = e->track;
    const fd_clip *c = &P.t[t].clip[e->clip];
    if (!landed_on(e))
        LD[t].grid = e->grid, LD[t].step = e->step, LD[t].clip = e->clip, LD[t].n = 0;
    if (++LD[t].n == m_step_notes(c, e->step, 0) && m_step_locks(c, e->step))
        d_trigless(t, c, e->step);
}

static void fire(int64_t until)
{
    int i, again = 1, guard = 8, nslid;
    uint8_t slid[FD_NSLID];                             /* (FD_NSLID: the notes a slide may end at once) */
    while (again && guard--) {
        again = 0;
        for (i = 0; i < ne; i++) {
            ev_t e = E[i];
            int j;
            if (e.tick >= until || !(g_fires >> e.track & 1))
                continue;
            g_fx.at = e.tick;                           /* (a bake after the MIDI effects: when it left) */
            E[i] = E[--ne];
            i--;
            if (e.type == 0) {
                ended(e.track, e.pitch, 1);
                continue;
            }
            if (e.type == 1 && (e.fl & EF_EARLY) && !g_fx.on && X[e.track].pre_valid && X[e.track].pre_at == e.grid) {
                fd_play as = Q.tr[e.track];
                if (!comes(e.track, e.grid, e.step, &as)) {
                    X[e.track].pre_valid = 0, unsend(e.track, e.grid), again = 1;     /* its step does not come (the item ends, a launch came since): if it is played after all, it is with the step */
                    continue;
                }
                if (other_round(&X[e.track], &as) && !in_round(e.track, &P.t[e.track].clip[e.clip], e.step, e.wp, as.cycle, as.passed)) {
                    hold_back(&e), again = 1;           /* it comes, but in a round this note does not play in: none of its hits, unless that round is taken back */
                    continue;
                }
            }
            const int glides = gl_on[e.track] && !g_fx.on;      /* (809: some place of the track's holds a note) */
            const gl_note gn = gl_of(&e);
            if (rx_all && !g_fx.on) {
                const rx_note rn = rx_of(&e, &gn);
                if (rx_takes(e.type, e.track, &rn, e.slide)) {
                    again = 1;                          /* a BAD RECEPTION deals this track's notes: its own do not start (808), and what glides to one ends there, as nobody comes (809) */
                    continue;
                }
            }
            if (glides) {
                gl_again(e.track, &gn);
                if (e.type == 1 && e.clip >= 0 && (landed_on(&e) || gl_due(e.track, e.clip, e.step)))
                    e.slide = 0;                        /* (a step that is landed on needs none) */
            }
            if (e.slide && (e.fl & EF_SHAPE) && z_key(e.track, e.pitch) >= 0)
                e.slide = 0;                            /* (a shaped note that slides onto its own pitch is struck: what sounds there has no line of its own to go by, 809) */
            nslid = 0;
            for (j = 0; j < ne; j++)                    /* the same note again: its old end is now (a slide's, after it, below) */
                if (E[j].type == 0 && E[j].track == e.track && E[j].pitch == e.pitch) {
                    if (!e.slide)
                        ended(e.track, e.pitch, 0);
                    else if (nslid < FD_NSLID)
                        slid[nslid++] = e.pitch;
                    else
                        ended(e.track, e.pitch, 0);
                    E[j] = E[--ne];
                    j--;
                }
            if (e.slide)                                /* a slide ends the notes before it only after it has them */
                for (j = 0; j < ne; j++)
                    if (E[j].type == 0 && E[j].track == e.track) {
                        if (nslid < FD_NSLID)
                            slid[nslid++] = E[j].pitch;
                        else
                            ended(e.track, E[j].pitch, 0);      /* (more than there is room for: ended now) */
                        E[j] = E[--ne];
                        j--;
                    }
            {
                /* the note on its own track, and on the track its notes are sent to as well. A switched-off track's
                 * note never starts; a muted one's plays, unheard, for its meter (docs/M0-AUDIT.md 135), and goes on
                 * to no other track; a track with its instrument off can still send its notes on */
                const unsigned fars = gate(e.track, 0) ? evs_of(e.track) : 0;     /* the tracks its notes go to as well (docs/M0-AUDIT.md 136) */
                const int own = q_plays(e.track), far = fars != 0;
                const int out = P.t[e.track].mo && gate(e.track, 0);      /* and out as MIDI, whether or not its own instrument is on */
                for (j = 0; j < nslid && glides; j++)   /* (the voice they give up goes by the new note's line) */
                    gl_end(e.track, slid[j], 0);
                const int came = glides && e.type == 1 && e.clip >= 0 && (e.fl & EF_HEAD);
                int ch = 0;
                if (!own && !far && !out) {
                    if (came)
                        gl_lose(e.track, &gn);
                    if (rx_all)
                        rx_given(0);                    /* (it is not: what is played by hand next is a hit of its own, 808) */
                    continue;
                }
                if (came && gl_land(e.track, &gn, own, fars, out)) {     /* a note glided here and goes on as this one: it is not struck (809) */
                    if (q_tap_land)
                        q_tap_land(e.track, e.pitch, e.tick);
                    if (own)
                        x_locks(e.track, &P.t[e.track].clip[e.clip], e.step);
                    landed(&e);
                    if (rx_all)
                        rx_given(1);
                    if (!gn.next)
                        ends(&e);
                    again = 1;
                    continue;
                }
                if ((e.fl & EF_SHAPE) && !g_fx.on)      /* its place first, so that it begins where its line does */
                    ch = gl_begin(e.track, &gn, e.tick);
                if (q_tap)
                    q_tap(e.track, e.pitch, e.vel, e.tick);
                if (own && e.clip >= 0)                 /* a trig: its locks on the track's effects hold from here */
                    x_locks(e.track, &P.t[e.track].clip[e.clip], e.step);
                /* through its MIDI effects (docs/DEVICES-PLAN.md 1.1), to its instrument, the other tracks and out */
                z_on_at(e.track, e.pitch, e.vel ? e.vel : 1, e.clip, e.step, e.slide, own, fars, out, ch);
                if (rx_all)
                    rx_given(0);
                for (j = 0; j < nslid; j++)             /* the notes slid from end now, after the new one has the voice */
                    z_slid(e.track, slid[j], evs_of(e.track));
                if (ch && gn.next) {                    /* (its place ends it, where it lands) */
                    gl_begun(e.track, ch, &gn, fars != 0);
                    again = 1;
                    continue;
                }
            }
            ends(&e);
            again = 1;
        }
    }
}

/* What BAD RECEPTION asks of the queue (badrec.h, 808). A look ahead is a bake (q_bake) from where the track is now, with
 * what waits in the queue before it */
#define FD_NEAR 128
static int glides_to(const rx_note *a, const rx_note *b) { return (a->fl & EF_NEXT) && (b->fl & EF_HEAD) && a->ts == b->step && a->tw == b->wp && llabs(a->land - b->tick) < FD_STEP / 4; }
int q_glides(int t, const rx_note *a, const rx_note *b) { return glides_to(a, b) && !m_way_why(&P.t[t], a->pitch, b->pitch); }
/* which of those notes a voice glides on to, one in the air now or of a note before it, so that they are not struck (809): as gl_land will have it, if nothing changes */
static void came(int t, const ev_t *e, rx_note *out, int n)
{
    int i, j, k, key[FD_NEAR], at[FD_NEAR];
    for (i = 0; i < n; i++) {                           /* by when: a voice may glide on over several */
        for (j = i; j > 0 && out[at[j - 1]].tick > out[i].tick; j--)
            at[j] = at[j - 1];
        at[j] = i;
    }
    for (i = 0; i < n; i++) {
        rx_note *q = &out[at[i]];
        const gl_note gn = gl_of(&e[at[i]]);
        k = gl_air[t] && (q->fl & EF_HEAD) ? gl_comes(t, &gn) : -1;
        for (j = 0; j < i && k < 0; j++)
            k = glides_to(&out[at[j]], q) ? key[at[j]] : -1;
        q->came = k >= 0 && !m_way_why(&P.t[t], k, q->pitch);
        key[at[i]] = q->came ? k : q->pitch;
    }
}
int q_ahead(int t, int64_t until, rx_note *out, int cap)
{
    static ev_t far[FD_NEAR];
    const fd_play p0 = Q.tr[t];
    const uint32_t rng0 = Q.rng;
    const uint16_t emit0 = g_emit[t];
    const __typeof__(X[0]) x0 = X[t];
    __typeof__(LN[0][0]) ln0[FD_NLANE];
    int i, n = 0, nexts = gl_air[t];
    cap = cap < FD_NEAR ? cap : FD_NEAR;
    for (i = 0; i < ne && n < cap; i++)
        if (E[i].type == 1 && E[i].track == t && E[i].tick < until)
            far[n++] = E[i];
    if (!(P.t[t].type == TY_AUDIO || P.t[t].seq == SQ_TUMBLE || p0.clip < 0 || (P.t[t].off & OFF_SEQ) || g_bake.on)) {
        memcpy(ln0, LN[t], sizeof ln0);
        g_bake.on = 1, g_bake.t = t, g_bake.n = 0, g_bake.cap = cap - n, g_bake.far = far + n;
        seq_of(t)->advance(t, until, 0);
        n += g_bake.n;
        g_bake.on = 0, g_bake.far = 0;
        Q.tr[t] = p0, Q.rng = rng0, g_emit[t] = emit0, X[t] = x0;
        memcpy(LN[t], ln0, sizeof ln0);
    }
    for (i = 0; i < n; i++) {
        const gl_note gn = gl_of(&far[i]);
        out[i] = rx_of(&far[i], &gn), nexts += gn.next;
    }
    if (nexts)
        came(t, far, out, n);
    return n;
}
int q_waits(int t, int pitch, int64_t until)
{
    int i, n = 0;
    for (i = 0; i < ne; i++)
        n += E[i].type == 1 && E[i].track == t && E[i].pitch == pitch && E[i].tick < until;
    return n;
}
void q_let_go(int t, int (*stays)(int t, int pitch, int64_t end))
{
    int i;
    for (i = 0; i < ne; i++)
        if (E[i].type == 0 && E[i].track == t && !(stays && stays(t, E[i].pitch, E[i].tick))) {
            const int pitch = E[i].pitch;
            E[i--] = E[--ne];
            ended(t, pitch, 0);
        }
    if (gl_on[t])                                       /* (those with TO NEXT have no end in the queue: 809) */
        gl_drop(t, stays);
}
void q_again(int t, int64_t tick, const rx_note *e, int len)
{
    const int n0 = ne;
    push(2, tick, t, e->clip, e->step, e->pitch, e->vel, len, 0);
    if (ne > n0)
        E[n0].fl = e->fl & (EF_SHAPE | EF_NEXT), E[n0].wp = e->wp, E[n0].tw = e->tw, E[n0].to = e->to, E[n0].ts = e->ts, E[n0].land = e->land, E[n0].grid = e->tick;
}
void q_deal(int t, int64_t tick, int clip, int step, int pitch, int vel, int len) { push(2, tick, t, clip, step, pitch, vel, len, 0); }

static void own_lanes(int t, int64_t t1)               /* the lanes of track t's clip that play by themselves, where its playhead is at t1 (core.h, LANE_*) */
{
    const fd_play *p = &Q.tr[t];
    const fd_clip *c = Q.playing && p->clip >= 0 && p->clip < FD_NCA && p->started && X[t].cur >= 0 && (seq_of(t) == &Q_STEP || seq_of(t) == &Q_LANES)
        && !(P.t[t].off & OFF_SEQ) ? &P.t[t].clip[p->clip] : 0;
    if (c && c->nlm) {                                  /* (between two steps only when it plays forward: any other way it moves a step at a time) */
        const float f = c->dir == DIR_FWD && p->dir > 0 && X[t].dur > 0 ? (float)(t1 - X[t].cur_t) / (float)X[t].dur : 0;
        d_lanes(t, c, X[t].cur, f);
    } else
        d_lanes(t, 0, 0, 0);
}
void q_process(float *l, float *r, int frames)
{
    int done = 0;
    memset(g_emit, 0, sizeof g_emit);
    rx_look();
    d_block();
    while (done < frames) {
        const int n = frames - done < CHUNK ? frames - done : CHUNK;
        int64_t t1;
        int t;
        x_clock(((double)(Q.tick - g_origin) + Q.frac) / (FD_STEP * 4.0));
        Q.frac += (double)n * (double)P.bpm * (FD_STEP * 4) / 60.0 / FD_SR;
        t1 = Q.tick + (int64_t)Q.frac;
        Q.frac -= (double)(int64_t)Q.frac;
        g_at = done;
        rc_step(t1, done);                              /* a recording begins or lands on its bar, before the clips launched on that bar */
        if (g_cin_end) {                                /* a count-in: a click a beat, the first of a bar higher; then the clock starts */
            const int64_t b0 = (Q.tick - g_cin_from + FD_STEP * 4 - 1) / (FD_STEP * 4);
            if (g_cin_end <= Q.tick) {
                g_cin_end = 0, g_cin_go = 1;
                q_play(1);
                g_cin_go = 0;
            } else if (g_cin_from + b0 * FD_STEP * 4 < t1 && g_cin_from + b0 * FD_STEP * 4 < g_cin_end)
                d_click(b0 % 4 == 0);
        }
        if (Q.playing && g_clk) {                       /* the clock out: a pulse every 192 ticks from where Play began */
            int64_t k = (Q.tick - g_origin + 191) / 192;
            for (; g_origin + k * 192 < t1; k++)
                mo_put(-1, 0xF8, 0, 0, 1);
        }
        if (Q.playing) {
            if (P.metro) {
                const int64_t b0 = (Q.tick - g_origin + FD_STEP * 4 - 1) / (FD_STEP * 4);
                if (g_origin + b0 * FD_STEP * 4 < t1)
                    d_click(b0 % 4 == 0);
            }
            if (g_jat >= 0 && g_jat < t1) {             /* a jump that waited lands on its line (611) */
                const int64_t at = g_jat;
                if (RT.st) {                            /* (notes recorded onto the timeline end with the move of the playhead, Record with them: 616) */
                    rt_end_now();
                    if (Q.rec)
                        rn_off_at(at);
                }
                Q.apos = g_jpos, g_jat = -1;
                arr_now(at, 1);
                g_anext = at + FD_STEP;
                touch_all();
            }
            const int recbar = Q.arec && g_anext < t1;
            const int64_t at16 = g_anext;
            if (g_anext < t1) {                         /* the arrangement's next sixteenth, or back to the loop's first */
                Q.apos++;
                if (P.loop_n && Q.apos == (int)(P.loop_a + P.loop_n)) {
                    Q.apos = (int)P.loop_a;
                    rt_step(1);                         /* (notes recorded onto the timeline: 616) */
                    arr_now(g_anext, 1);
                } else
                    rt_step(0), arr_now(g_anext, 0);
                g_anext += FD_STEP;
                touch_all();                            /* (the values the hand holds, written at the new sixteenth: 518) */
            }
            rn_before(t1);                              /* a new clip's recording ended on this bar line (365) */
            if (rx_all)
                rx_clock();                             /* (and before the clips: a lock on their first step, with no note on it, is told to a radio as they begin: 815) */
            for (t = 0; t < FD_NT; t++) {
                fd_play *p = &Q.tr[t];
                follow(t, t1);
                if (p->queued != -1 && p->qtick < t1) {
                    int on = runs_on(t, p->queued, p->qtick);
                    if (!on)
                        d_all_off(t);
                    p->clip = (int8_t)(p->queued == -2 ? -1 : p->queued);
                    p->queued = -1;
                    start_at(t, p->qtick, p->qoff);
                    p->qoff = 0;
                    if (on && g_stays[t] < 0)           /* (it came to another step after all) */
                        d_all_off(t), on = 0;
                    if (on)
                        clip_up(t, g_stays[t]);
                    else
                        keys_up(t, g_stays[t]);         /* (after the instrument has let go: a key the hand holds may sound again) */
                }
                if (p->clip >= 0)
                    seq_of(t)->advance(t, t1, n);
                rn_after(t);                            /* .. or grown a bar (365) */
            }
            {
                int s2;
                for (s2 = 0; s2 < 3; s2++) {            /* the strips' clips (230) */
                    fd_play *p = &Q.sx[s2];
                    follow(FD_NT + s2, t1);             /* (its clip's FOLLOW, as a track's: 274) */
                    if (p->queued != -1 && p->qtick < t1) {
                        p->clip = (int8_t)(p->queued == -2 ? -1 : p->queued);
                        p->queued = -1;
                        sx_start_at(s2, p->qtick, p->qoff);     /* (an item entered part way: 515) */
                        p->qoff = 0;
                    }
                    if (p->clip >= 0)
                        sx_advance(s2, t1);
                    sx_holds(s2, t1);
                }
            }
            if (recbar)                                 /* the session written into it: after the launches that fell on this sixteenth have happened */
                arr_rec(at16);
        }
        {                                               /* the timeline's lanes of devices' values, while the arrangement plays: under the clips' own lanes (516) */
            float ap = 0;
            const int on = q_arr_pos(&ap);
            for (t = 0; t < FD_NT; t++) {               /* (an effect's to its own layer, x_tlanes; the instrument's and a kit pad's through the lanes, d_lanes) */
                fd_lock tk[FD_NAL], fx[FD_NAL], in[FD_NAL];
                const int n = on && fol(t) ? tl_locks(t, &P.t[t].tl, ap, tk) : 0;     /* (while it follows its arrangement: 517) */
                int i, s, nf = 0, ni = 0;
                for (i = 0; i < n; i++) {
                    for (s = 0; s < FD_NINS && !(P.t[t].ins[s] != IN_NONE && P.t[t].id_ins[s] == tk[i].inst); s++)
                        ;
                    if (s < FD_NINS)
                        fx[nf++] = tk[i];
                    else
                        in[ni++] = tk[i];
                }
                x_tlanes(t, fx, nf);
                d_lanes_tl(t, in, ni);
            }
        }
        const unsigned radios = rx_all;
        if (radios) {                                   /* a radio's own notes, locks and lanes first, then its choices, and then the notes they are about (BAD RECEPTION, 808) */
            rx_clock(), g_fires = radios, fire(t1), g_fires = ~0u;
            for (t = 0; t < FD_NT; t++)
                if (radios >> t & 1)
                    own_lanes(t, t1);
            rx_before(Q.tick, t1);
        }
        fire(t1);
        gl_run(t1, (double)t1 + Q.frac, n);             /* where each shaped note's bend and pressure are, before the MIDI effects that take each note (809) */
        for (t = 0; t < FD_NT; t++) {
            if (!(radios >> t & 1))
                own_lanes(t, t1);
            bend_rec(t, t1);
        }
        for (t = 0; t < 3; t++) {                       /* .. and a strip's, as a track's (271) */
            const fd_play *p = &Q.sx[t];
            const int h = FD_NT + t;
            const fd_clip *c = Q.playing && p->clip >= 0 && p->clip < FD_NCA && p->started && X[h].cur >= 0 ? &P.sclip[t][p->clip] : 0;
            fd_lock ek[FD_NLM], tk[FD_NAL];
            uint8_t rel[FD_NLM];
            float ap = 0;
            const float f = c && c->dir == DIR_FWD && p->dir > 0 && X[h].dur > 0 ? (float)(t1 - X[h].cur_t) / (float)X[h].dur : 0;
            const int n = c && c->nlm ? m_lanes_at(c, X[h].cur, f, ek, rel) : 0;
            x_slanes(t, ek, rel, n);
            x_stlanes(t, tk, fol(h) && q_arr_pos(&ap) ? tl_locks(h, &P.stl[t], ap, tk) : 0);       /* .. its timeline's lanes of its effects' values, a layer of their own under them (516, 811) */
        }
        {                                               /* and a track's lanes on the timeline, while the arrangement plays (core.h, fd_apt) */
            float ap = 0, av[MX_LMUTE + 1];
            const int on = q_arr_pos(&ap);
            for (t = 0; t < FD_NT; t++)                 /* (while it follows its arrangement: 517; a value the hand holds, the hand's: 518) */
                x_mix_arr(t, on && fol(t) && P.t[t].napt ? tl_mix(t, ap, av) : 0, av);
            for (t = 0; t < 3; t++)                     /* (a strip's: its level, a return's pan and mute, 515) */
                x_smix_arr(t, on && fol(FD_NT + t) && P.stl[t].napt ? tl_mix(FD_NT + t, ap, av) : 0, av);
        }
        const int ext = z_states() > 0;
        if (ext)
            md_bend_run(n);                             /* the pitch wheels, before the devices from outside that are told of them (806) */
        z_tick(Q.tick, t1, n);                          /* the MIDI effects that play by themselves: an arp, a repeat, a late note (docs/DEVICES-PLAN.md 1.1), and those from outside (806) */
        if (!ext)
            md_bend_run(n);                             /* .. and where there is none, before what hears them (794) */
        md_bend_out();
        each_out();                                     /* (each note's own, out as MIDI: 807) */
        mods_tick(n);                                   /* the modulators, once the stretch's notes have begun (1.2) */
        d_render(l + done, r + done, n);
        Q.tick = t1;
        done += n;
    }
    rc_block_end();
    g_frames += (uint64_t)frames;
    g_at = 0;                                           /* what a command starts between blocks falls on the next block's first frame */
}

/* ------------------------------------------------------------------ baking (core.h) */
/* What track t's clip ci plays over that many bars after its MIDI effects that are switched on: the clip's notes
 * through the sequencer and then each effect, as when it plays, nothing sounding. An effect that needs held keys hears
 * the clip's notes, as when it plays; one with chance in it is baked as it fell. The track's effects begin afresh
 * before and after, and what was queued to play is kept aside and put back */
int q_bake_fx(int t, int ci, int bars, fd_bk *out, int cap)
{
    static ev_t keep[NEV];
    const int nkeep = ne;
    const fd_play p0 = Q.tr[t];
    const int64_t tick0 = Q.tick, end = (int64_t)bars * FD_BAR;
    const uint32_t rng0 = Q.rng;
    const uint16_t emit0 = g_emit[t];
    const __typeof__(X[0]) x0 = X[t];
    __typeof__(LN[0][0]) ln0[FD_NLANE];
    void (*tap)(int, int, int, int64_t) = q_tap;
    int64_t tick = 0;
    double frac = 0;
    int p;
    if (t < 0 || t >= FD_NT || ci < 0 || ci >= FD_NCA || bars < 1 || P.t[t].type == TY_AUDIO)
        return 0;
    memcpy(ln0, LN[t], sizeof ln0);
    memcpy(keep, E, sizeof E[0] * (size_t)ne), ne = 0;
    q_tumble_keep(t, 0);
    z_hush(t);
    z_bake(t, 1);
    g_fx.on = 1, g_fx.t = t, g_fx.n = 0, g_fx.cap = cap, g_fx.out = out, g_fx.at = 0;
    for (p = 0; p < 128; p++)
        g_fx.on_i[p] = -1;
    q_tap = 0;
    Q.tick = 0;
    Q.tr[t].clip = (int8_t)ci, Q.tr[t].queued = -1;
    start_head(t, 0);
    g_bakeend = end;
    while (tick < end) {                                /* the clock's own arithmetic (q_process), with nothing made to sound */
        int64_t t1;
        frac += (double)CHUNK * (double)P.bpm * (FD_STEP * 4) / 60.0 / FD_SR;
        t1 = tick + (int64_t)frac;
        frac -= (double)(int64_t)frac;
        t1 = t1 > end ? end : t1;                       /* (not the step after the last: its early notes would fall before the end) */
        Q.tick = tick, g_fx.at = tick;
        seq_of(t)->advance(t, t1, CHUNK);
        fire(t1);
        g_fx.at = t1;                                   /* (what an effect plays by itself, in this stretch: its notes are due by its end) */
        z_tick_one(t, tick, t1, CHUNK);
        tick = t1;
    }
    g_fx.at = end;                                      /* what still sounds ends at the end */
    z_hush(t);
    z_bake(t, 0);
    for (p = 0; p < 128; p++)
        if (g_fx.on_i[p] >= 0)
            out[g_fx.on_i[p]].len = (int)(end - g_fx.on_at[p]);
    g_fx.on = 0, q_tap = tap, g_bakeend = INT64_MAX;
    memcpy(E, keep, sizeof E[0] * (size_t)nkeep), ne = nkeep;
    x_lock_clear(t);
    Q.tr[t] = p0, Q.tick = tick0, Q.rng = rng0, g_emit[t] = emit0, X[t] = x0;
    memcpy(LN[t], ln0, sizeof ln0);
    q_tumble_keep(t, 1);
    return g_fx.n;
}
int q_bake(int t, int ci, int bars, fd_bk *out, int cap)
{
    const fd_play p0 = Q.tr[t];
    const int64_t tick0 = Q.tick, end = (int64_t)bars * FD_BAR;
    const uint32_t rng0 = Q.rng;
    const uint16_t emit0 = g_emit[t];
    const __typeof__(X[0]) x0 = X[t];
    __typeof__(LN[0][0]) ln0[FD_NLANE];
    int64_t tick = 0;
    double frac = 0;
    if (t < 0 || t >= FD_NT || ci < 0 || ci >= FD_NCA || bars < 1 || P.t[t].type == TY_AUDIO)
        return 0;
    memcpy(ln0, LN[t], sizeof ln0);
    q_tumble_keep(t, 0);
    g_bake.on = 1, g_bake.t = t, g_bake.n = 0, g_bake.cap = cap, g_bake.out = out;
    Q.tick = 0;
    Q.tr[t].clip = (int8_t)ci, Q.tr[t].queued = -1;
    start_head(t, 0);
    g_bakeend = end;
    while (tick < end) {                                /* the clock's own arithmetic (q_process), with nothing made to sound */
        int64_t t1;
        frac += (double)CHUNK * (double)P.bpm * (FD_STEP * 4) / 60.0 / FD_SR;
        t1 = tick + (int64_t)frac;
        frac -= (double)(int64_t)frac;
        t1 = t1 > end ? end : t1;
        Q.tick = tick;
        seq_of(t)->advance(t, t1, CHUNK);
        tick = t1;
    }
    g_bake.on = 0, g_bakeend = INT64_MAX;
    Q.tr[t] = p0, Q.tick = tick0, Q.rng = rng0, g_emit[t] = emit0, X[t] = x0;
    memcpy(LN[t], ln0, sizeof ln0);
    q_tumble_keep(t, 1);
    return g_bake.n;
}

/* ------------------------------------------------------------------ the pads */
static int g_semis;                                     /* q_pad_semis is striking: so many semitones off */
static int g_from = ZF_PAD;                             /* where the note q_pad is given comes from (ZF_*): MIDI in says so */
static uint32_t g_pitched[FD_NT];                       /* the pads struck off their pitch and still down, a bit a pad: they went round the MIDI effects, and so do their ends */
void q_pad_semis(int t, int pad, int semis, int vel)
{
    if (P.t[t &= FD_NT - 1].type != TY_KIT)
        return;
    g_semis = semis < -48 ? -48 : semis > 48 ? 48 : semis;
    q_pad(t, 36 + (pad & (FD_NPAD - 1)), vel);
    g_semis = 0;
}
/* Capture (docs/DESIGN.md 9, docs/M0-AUDIT.md 99): the notes played by hand that were not recorded are kept, the
 * latest of them, each with where it fell. One played while its track's clip ran has its step, as a recorded one would;
 * one played otherwise has only its time. A capture writes a track's into a clip and forgets them */
#define NCAP 128
typedef struct { uint8_t t, pitch, vel, held; int8_t semis, micro; int16_t step; int64_t t0, t1; } capn;
static capn CP[NCAP];
static int g_ncap, g_recq;
void q_rec_quant(int on) { g_recq = on != 0; }
void q_capture_clear(void) { g_ncap = 0; }
int q_capture_n(int t)
{
    int i, n = 0;
    for (i = 0; i < g_ncap; i++)
        n += CP[i].t == t;
    return n;
}
static void cap_on(int t, int pitch, int vel, int semis, int step, int micro)
{
    capn *q;
    int i, last = -1;
    for (i = 0; i < g_ncap; i++)
        if (CP[i].t == t)
            last = i;
    /* another phrase: the track's earlier notes are let go when these are of the other kind (on the clip's steps, or
     * free), or come more than two bars after the last */
    if (last >= 0 && ((CP[last].step >= 0) != (step >= 0) || Q.tick - CP[last].t0 > 2 * FD_BAR)) {
        int n = 0;
        for (i = 0; i < g_ncap; i++)
            if (CP[i].t != t)
                CP[n++] = CP[i];
        g_ncap = n;
    }
    if (g_ncap == NCAP)
        memmove(&CP[0], &CP[1], sizeof CP[0] * (NCAP - 1)), g_ncap--;
    q = &CP[g_ncap++];
    q->t = (uint8_t)t, q->pitch = (uint8_t)pitch, q->vel = (uint8_t)vel, q->held = 1, q->semis = (int8_t)semis, q->micro = (int8_t)micro;
    q->step = (int16_t)step, q->t0 = q->t1 = Q.tick;
}
static void cap_off(int t, int pitch)
{
    int i;
    for (i = g_ncap - 1; i >= 0; i--)
        if (CP[i].t == t && CP[i].pitch == pitch && CP[i].held) {
            CP[i].held = 0, CP[i].t1 = Q.tick;
            return;
        }
}
/* A capture is in two halves, so that the command that writes the notes carries them (docs/M0-AUDIT.md 100): the
 * track's kept notes are taken out of the buffer as records of eight bytes, worked out against the clip they are for,
 * and the records are written into the clip. A record: the step as int16 (a note played over the running clip has
 * the step it fell on; one played with the clock stopped has -1 less how many steps after the first it came), pitch,
 * velocity, semitones off (a kit's pad), micro, and its length in the clip's sub-steps as uint16 */
int q_capture_take(int t, int ci, uint8_t *out, int max)
{
    const fd_clip *c = &P.t[t].clip[ci];
    const int unit = FD_SPEED_TICKS[c->speed & 7] / FD_SUB, st = FD_SPEED_TICKS[c->speed & 7];
    int64_t first = -1;
    int i, n = 0, got = 0;
    for (i = 0; i < g_ncap; i++) {
        const capn *q = &CP[i];
        int s, micro, len;
        if (q->t != t || got >= max) {
            CP[n++] = *q;
            continue;
        }
        len = (int)(((q->held ? Q.tick : q->t1) - q->t0) / unit);
        len = len < 2 ? 2 : len > 64 * FD_SUB ? 64 * FD_SUB : len;
        if (q->step >= 0) {
            s = q->step, micro = q->micro;
        } else {
            const int64_t off = q->t0 - (first < 0 ? (first = q->t0) : first);
            const int k = (int)((off + st / 2) / st);
            micro = (int)((off - (int64_t)k * st) / FD_MICRO);
            s = -1 - (k > 30000 ? 30000 : k);
        }
        micro = g_recq ? 0 : micro < -23 ? -23 : micro > 23 ? 23 : micro;
        out[0] = (uint8_t)(s & 255), out[1] = (uint8_t)((s >> 8) & 255), out[2] = q->pitch, out[3] = q->vel;
        out[4] = (uint8_t)q->semis, out[5] = (uint8_t)(int8_t)micro, out[6] = (uint8_t)(len & 255), out[7] = (uint8_t)(len >> 8);
        out += 8, got++;
    }
    g_ncap = n;
    return got;
}
/* the records into that clip; how many notes. The clip is the caller's to keep for undo first */
int q_capture_write(int t, int ci, const uint8_t *in, int n)
{
    fd_clip *c = &P.t[t].clip[ci];
    int i, done = 0, top = -1, fresh = c->nn == 0;
    for (i = 0; i < n; i++) {
        const int s = (int16_t)(in[i * 8] | in[i * 8 + 1] << 8);
        if (s < 0 && -1 - s > top)
            top = -1 - s;
    }
    if (top >= 0 && fresh) {                            /* an empty clip is made long enough: one, two, four or eight bars, or all it can be */
        int steps = 16;
        while (steps < top + 1 && steps < FD_NS)
            steps *= 2;
        c->la = 0, c->lo = 0, c->len = (uint16_t)steps, c->pages = (uint16_t)((steps + 15) / 16);
        m_clip_fit(c);
    }
    for (i = 0; i < n; i++, in += 8) {
        const int raw = (int16_t)(in[0] | in[1] << 8), pitch = in[2] & 127, vel = in[3] & 127, semis = (int8_t)in[4];
        const int span = c->len ? c->len : 16;
        int s, at, micro = (int8_t)in[5], len = in[6] | in[7] << 8;
        s = raw >= 0 ? m_clip_start(c) + (raw - m_clip_start(c) + 16 * FD_NS) % span : m_clip_start(c) + (-1 - raw) % span;
        micro = micro < -23 ? -23 : micro > 23 ? 23 : micro;
        len = len < 2 ? 2 : len > 64 * FD_SUB ? 64 * FD_SUB : len;
        if (!vel)
            continue;
        if (P.t[t].type == TY_KIT) {
            const uint32_t sid = P.t[t].slot[(pitch - 36) & (FD_NPAD - 1)].sid;
            if (semis) m_lock_set(c, s, sid, PS_PITCH, (float)(semis < -48 ? -48 : semis > 48 ? 48 : semis));
            else m_lock_del(c, s, sid, PS_PITCH);
        }
        if ((at = m_note_add(c, s, pitch, vel, FD_SUB, micro)) >= 0) {
            int j;
            m_shape_set(&c->n[at], -1, 0);
            for (j = 0; j < c->nn; j++)
                if (c->n[j].step == s && c->n[j].pitch == pitch)
                    c->n[j].len = (uint16_t)len;
            done++;
        }
    }
    if (done)
        c->used = 1, st_mark();
    return done;
}
void q_pad(int t, int pitch, int vel)
{
    fd_play *p = &Q.tr[t];
    if (vel) {
        if (g_semis) {                                  /* a kit's pad struck off its pitch, by hand: the pad itself */
            if (q_plays(t))
                d_pad_pitched(t, pitch - 36, g_semis, vel);
            if (pitch >= 36 && pitch < 36 + 32)
                g_pitched[t] |= 1u << (pitch - 36);
        } else                                          /* through its MIDI effects, to its instrument; to other tracks' as well; out as MIDI */
            z_on(t, pitch, vel, -1, 0, 0, g_from, q_plays(t), gate(t, 0) ? evs_of(t) : 0, P.t[t].mo && gate(t, 0));
        if (rec_ok(t)) {                                /* recorded where it was played */
            rec_take(t, pitch, vel);
        } else if (P.t[t].seq != SQ_TUMBLE && P.t[t].type != TY_AUDIO && P.t[t].type != TY_EMPTY) {     /* not recorded: kept, for a capture */
            int s = -1, micro = 0;
            if (Q.playing && p->clip >= 0 && p->started) {
                const fd_clip *c = &P.t[t].clip[p->clip];
                int64_t off = Q.tick - X[t].cur_t;
                s = X[t].cur;
                if (off > X[t].dur / 2)
                    s = m_clip_start(c) + p->pos, off -= X[t].dur;
                micro = (int)(off / FD_MICRO);
                micro = micro < -23 ? -23 : micro > 23 ? 23 : micro;
            }
            cap_on(t, pitch, vel, g_semis, s, micro);
        }
        return;
    }
    cap_off(t, pitch);
    z_key_press(t, pitch, 0);                           /* (a key that is up is pressed no more: 807) */
    if (pitch >= 36 && pitch < 36 + 32 && (g_pitched[t] >> (pitch - 36) & 1)) {
        g_pitched[t] &= ~(1u << (pitch - 36));
        d_note_off(t, pitch);                           /* (a pad struck off its pitch sounded only on its own track, past the MIDI effects) */
    } else
        z_off_hand(t, pitch, g_from, evs_of(t));
    rec_let(t, pitch);
}
/* Recording: a note played on track t, or come to it from another track (docs/mockups/midifx/NOTES.md 2), written into
 * the clip it plays where it was played; its length when it is let go */
/* Armed (docs/mockups/arm/NOTES.md): the chosen track always; another as well while its bit is on. An audio track is
 * never armed as well. Only an armed track writes */
int q_armed(int t)
{
    return t == P.trk || ((P.arm >> t & 1) && P.t[t].type != TY_AUDIO);
}
/* One Record pass, from Record on to Record off: the clips it writes into are kept for undo, each before its first
 * note, as one step together */
static int g_rpass;
static uint64_t g_rkept[FD_NT][(FD_NCA + 63) / 64];
/* A new clip recorded into an empty slot (REC_CLIP, docs/PAGE-CLIPS-SPEC.md 3, docs/M0-AUDIT.md 365 and 383): while Record is on it grows a bar
 * ahead of its playhead. The recording is its clip's, not a slot number's: it keeps the tick its own clip began (never the player's t0, which
 * every launch sets), and a row moved under it takes it along (q_rec_shift); a command that would change or replace the clip ends it first
 * (core/cmd.c). Ended at once (RECORD 0, the clock stopped, a command) it is cut to the bars it had begun; left by its player for another clip
 * or a stop, it is cut to the bars begun when that one takes over; RECORD 2 ends it on its own clip's coming bar line, cut there to the whole
 * bars, its playhead going on from its first step with no gap. Ended before its clip began: the slot is empty again, its wait withdrawn, what
 * played plays on and the chosen clip is the one before. Record going off ends every one: none is left growing with Record off. The Move
 * never starts one: its recording is as it was */
typedef struct {
    int8_t c1;          /* the clip and 1; 0 none */
    int8_t was;         /* the clip the player held before REC_CLIP (with the clock stopped, REC_CLIP puts its clip there at once) */
    int8_t wq;          /* .. and what waited on it then: a clip, a stop (-2) or nothing (-1) (H1, 501) */
    uint8_t speed;      /* the speed it is recorded at: a change of it ends the recording first (F, 394) */
    uint8_t sel0;       /* the track's chosen clip before REC_CLIP */
    uint8_t used0;      /* the slot's used mark before REC_CLIP (a used blank slot: the chosen one, a new track's first: 456) */
    int max;            /* the furthest step its playhead reached, -1 none yet */
    int64_t t0;         /* the tick its own clip began; -1 not yet */
    int64_t end;        /* RECORD 2: it ends on this tick, its clip's coming bar line; -1 none */
} rn_t;
static rn_t RN[FD_NT];
static int64_t g_recend = -1;                           /* RECORD 2: Record goes off on this tick (the last recording's line; with none, the coming bar line); -1 none */
static int64_t rn_barlen(int t)                         /* a bar of it: one page of the clip as it plays (a triplet feel's page is 12 live steps: F, 392) */
{
    const fd_clip *cl = &P.t[t].clip[RN[t].c1 - 1];
    const int a = m_clip_start(cl), st = FD_SPEED_TICKS[RN[t].speed & 7];     /* (at the speed it was recorded at: F, 394) */
    int s, n = 0;
    for (s = 0; s < 16; s++)
        n += !m_dead(cl, a + s);
    return (int64_t)(n ? n : 16) * (cl->feel ? st * 4 / 3 : st);
}
static void rn_cut(int t, int bars)
{
    fd_clip *cl = &P.t[t].clip[RN[t].c1 - 1];
    const int top = FD_NPAGE - (cl->la >= FD_NPAGE ? FD_NPAGE - 1 : cl->la);      /* (its loop's first page kept as it is: CLIP_SPAN's limit, 383) */
    bars = bars < 1 ? 1 : bars > top ? top : bars;
    cl->len = (uint16_t)(bars * 16), cl->pages = (uint16_t)(cl->la + bars);
    fd_touch_clip(t, RN[t].c1 - 1);
}
/* the bars begun by tick at, counted from when its own clip began */
static int rn_bars(int t, int64_t at)
{
    const int64_t bar = rn_barlen(t), d = at - RN[t].t0;
    return d <= 0 || bar <= 0 ? 1 : (int)((d - 1) / bar) + 1;
}
static void rn_end_at(int t, int64_t at);
static void rn_end_now(int t) { rn_end_at(t, Q.tick + 1); }
static void rn_end_at(int t, int64_t at)                /* ended at once (by tick at): the bars begun, or never begun and empty again */
{
    const int c = RN[t].c1 - 1;
    fd_play *p = &Q.tr[t];
    if (!RN[t].c1)
        return;
    if (RN[t].t0 < 0) {                                 /* its wait withdrawn and what played plays on; the chosen clip the one before (Q3, 384) */
        m_clip_init(&P.t[t].clip[c]);
        P.t[t].clip[c].used = (uint8_t)(RN[t].used0 || m_own_refs(&P.t[t].tl, c) > 0);     /* (put back as it was, its used mark too: 456; a slot timeline items play stays a
                                                           clip, empty, as F1 and the owner's choice b: clip-fuzz's seed 253, 520) */
        fd_touch_clip(t, c);
        if (p->queued == c)                             /* (the player as it was just before REC_CLIP, its wait included: a stop a move or a delete set waits on: H1, 501) */
            p->queued = RN[t].wq;
        if (p->clip == c)
            p->clip = RN[t].was;
        if (p->queued == -1 && p->clip >= 0 && p->clip < FD_NCA && !P.t[t].clip[p->clip].used)
            q_launch_at(t, -1, q_when(t, -1));          /* (what it plays was emptied meanwhile, and nothing waits: it stops at its launch time, as a delete's does:
                                                           answers 4 and 15; clip-fuzz's seed 911, 519) */
        if (P.t[t].clip_sel == c && RN[t].sel0 != c)
            P.t[t].clip_sel = RN[t].sel0 % FD_NC, fd_touch_track(t);
        if (!P.t[t].clip[P.t[t].clip_sel % FD_NC].used)  /* (a chosen clip is always one of the track's clips: its slot marked so, as a row's delete leaves it: E, 392;
                                                           also where rows taken out made the one before the recording its own slot: clip-fuzz's seed 879, 546) */
            P.t[t].clip[P.t[t].clip_sel % FD_NC].used = 1, fd_touch_clip(t, P.t[t].clip_sel % FD_NC);
    } else
        rn_cut(t, rn_bars(t, at));
    RN[t].c1 = 0, RN[t].end = -1;
}
/* Notes recorded onto the timeline where it is empty (REC_TL; the arranger on the Move, engine work 1: 616), as AUDIO_REC -1 records sound there (593): a
 * new clip of the timeline's own, from the bar it begins on, an item of it laid there a bar long when the playhead comes to it, and a bar longer each
 * time the playhead comes into the bar after it, what it grows over giving way; so it is always the bars begun. It ends at once by Record off, a stop,
 * a move of the playhead or another of it; at the timeline's next bar line by RECORD 2; by itself at the loop's end and at a clip's sixteen bars, Record
 * going off with it. Ended before it began, nothing of it is laid. One at a time. Its step of undo is kept as it begins, with the pass's (617) */
int q_rtl_track(void) { return RT.st ? RT.t : -1; }
void q_rtl_end(void) { rt_end_now(); }
int q_rtl_clip(void) { return RT.st == 2 ? RT.cl : -1; }
void q_rtl_now(float *o)                                /* .. as a page is told it (721): the track or -1, where it begins, the bars begun, 1 waiting 2 recording */
{
    o[0] = RT.st ? (float)RT.t : -1.0f, o[1] = RT.st ? (float)RT.at : 0, o[2] = RT.st == 2 ? (float)RT.len : 0, o[3] = (float)RT.st;
}
static void rt_finish(int off)                         /* ended by itself (its line, the loop's end, full): Record goes off with it */
{
    RT.st = 0;
    if (off && Q.rec)
        rn_off_at(g_anext);
}
static void rt_end_now(void)
{
    if (RT.st)
        RT.st = 0;
}
static void rt_lost(int why)                           /* ended while it waited, with nothing of it, and the player told (617), of each one asked for, and why (691) */
{
    RT.st = 0;
    rec_lost(why, 1);
}
static void rt_begin(void)
{
    const int t = RT.t;
    fd_tline *tl = &P.t[t].tl;
    const int cl = m_own_slot(tl, P.t[t].clip);         /* (the one free now: the one it was told may have been taken while it waited, 683) */
    fd_clip *c;
    if (!fol(t) || cl < 0 || !m_arr_fits(tl, RT.at, 16) || P.t[t].type == TY_AUDIO) {     /* (its track taken to its session, 681, or no room any more) */
        rt_lost(!fol(t) ? RL_SESSION : RL_ROOM);
        return;
    }
    RT.cl = (int8_t)cl, c = &P.t[t].clip[cl];
    /* its step of undo, kept as it begins: one that never began leaves none (617) */
    u_push_arr_rec(t, g_rpass);
    u_push_rec(t, cl, g_rpass);                         /* (the slot as it was, by a step of its own: kept once, so no second keep of it, 595) */
    u_own_seal(1);
    g_rkept[t][cl >> 6] |= 1ull << (cl & 63);
    m_clip_init(c);
    c->used = 1, c->src = 255;                          /* (made from no session clip: LINK is refused, as ARR_NEW's) */
    fd_own_name(t, cl);
    m_arr_lay(tl, RT.at, 16, cl, 0);
    RT.len = 16, RT.st = 2;
    fd_touch_clip(t, cl);
    Q.touched_arr |= (uint16_t)(1u << t);
}
/* whether the playhead, going on as the loop is now, still comes to sixteenth `at` */
static int rt_comes(int at)
{
    const int e = P.loop_n && Q.apos < (int)(P.loop_a + P.loop_n) ? (int)(P.loop_a + P.loop_n) : -1;     /* where it goes round, if it does */
    return at > Q.apos ? e < 0 || at < e : e >= 0 && at >= (int)P.loop_a;
}
static void rt_step(int wrapped)                       /* the playhead has just come to Q.apos (wrapped: by the loop) */
{
    if (RT.st == 2) {
        const fd_tline *tl = &P.t[RT.t].tl;
        const int i = m_arr_at(tl, RT.at);
        if (wrapped)
            rt_finish(1);                               /* (the loop's end, as 593's) */
        else if (!fol(RT.t) || i < 0 || (int)tl->arr[i].at != RT.at || tl->arr[i].clip != RT.cl || tl->arr[i].len != RT.len)
            rt_end_now();                               /* (its track taken to its session; its item changed by another hand: it ends where it got to, Record as it is) */
        else if (Q.apos == RT.at + RT.len) {
            if ((RT.end16 >= 0 && Q.apos >= RT.end16) || RT.len + 16 > FD_NS)
                rt_finish(1);                           /* (RECORD 2's line, or a clip's sixteen bars) */
            else {
                fd_clip *c = &P.t[RT.t].clip[RT.cl];
                RT.len += 16;
                c->len = (uint16_t)RT.len, c->pages = (uint16_t)(RT.len / 16);
                m_arr_lay(&P.t[RT.t].tl, RT.at, RT.len, RT.cl, 0);
                fd_touch_clip(RT.t, RT.cl);
                Q.touched_arr |= (uint16_t)(1u << RT.t);
            }
        }
    }
    if (RT.st == 1 && Q.apos == RT.at)
        rt_begin();
    else if (RT.st == 1 && !rt_comes(RT.at))            /* (the loop set in front of its bar, or taken elsewhere, while it waited: 682) */
        rt_lost(RL_LOOP);
}
/* REC_TL asked for on track t (cmd.c has refused what it refuses): it begins on the timeline's next bar
 * while playing (at once on one), at the playhead when the clock starts. Result: the slot its clip will take */
int q_rtl_start(int t)
{
    const int cl = m_own_slot(&P.t[t].tl, P.t[t].clip);
    if (cl < 0)
        return -1;
    rt_end_now();
    if (!Q.rec)
        q_rec_pass();
    q_arr_follow(t, 1);
    RT.t = (int8_t)t, RT.cl = (int8_t)cl, RT.st = 1, RT.len = 0, RT.end16 = -1;
    if (Q.playing) {
        int at;
        const int64_t tk = q_arr_bar(&at);
        RT.at = at;
        if (tk <= Q.tick)                               /* (on a bar line now) */
            rt_begin();
    } else
        RT.at = Q.apos;
    return cl;
}
static void rn_reset(void) { memset(RN, 0, sizeof RN), g_recend = -1, RT.st = 0; }
static void rn_off_at(int64_t at)                       /* Record off by itself (at that tick): what RECORD 0 does to it; every recording ends with it */
{
    int t;
    rt_end_now();
    for (t = 0; t < FD_NT; t++)
        rn_end_at(t, at);
    Q.rec = 0, g_recend = -1;
    fd_rec_off();
}
static void rn_off(void) { rn_off_at(Q.tick + 1); }
void q_rec_new(int t, int c, int sel0, int was, int wq, int used0)
{
    const fd_play *p = &Q.tr[t];
    if (t < 0 || t >= FD_NT || c < 0 || c >= FD_NC)
        return;
    RN[t].c1 = (int8_t)(c + 1), RN[t].was = (int8_t)was, RN[t].wq = (int8_t)(wq == c ? -1 : wq), RN[t].sel0 = (uint8_t)(sel0 & (FD_NC - 1)), RN[t].used0 = (uint8_t)(used0 != 0);
    RN[t].max = -1, RN[t].t0 = -1, RN[t].end = -1, RN[t].speed = P.t[t].clip[c].speed;
    if (Q.playing && p->clip == c && p->queued == -1)  /* (its launch started the clock and the clip with it, just now) */
        RN[t].t0 = p->t0;
}
int q_rec_begun(int t) { return t >= 0 && t < FD_NT && RN[t].c1 && RN[t].t0 >= 0; }
int q_rec_clip(int t) { return t >= 0 && t < FD_NT && RN[t].c1 ? RN[t].c1 - 1 : -1; }
int q_rec_sel0(int t) { return t >= 0 && t < FD_NT ? RN[t].sel0 : 0; }
/* a clip of track t moved within it, from slot `from` to `to`, while a new clip is being recorded on it: what the recording keeps of the track
 * before it (the chosen clip, what its player held, the wait it had) follows that clip, as the rows move them (the design session's answer 15, 517) */
void q_rec_gone(int t, int c)                           /* clip c left track t (moved away, deleted) while it records a new clip: a wait the recording keeps on it is dropped (519) */
{
    if (t >= 0 && t < FD_NT && RN[t].c1 && RN[t].wq == c)
        RN[t].wq = -1;
}
void q_rec_moved(int t, int from, int to)
{
    if (t < 0 || t >= FD_NT || !RN[t].c1 || from < 0 || from >= FD_NC || to < 0 || to >= FD_NC)
        return;
    if (RN[t].sel0 == from)
        RN[t].sel0 = (uint8_t)to;
    if (RN[t].was == from)
        RN[t].was = (int8_t)to;
    if (RN[t].wq == from)
        RN[t].wq = (int8_t)to;
}
void q_rec_cut(int t, int off)
{
    if (t >= 0 && t < FD_NT)
        rn_end_now(t);
    if (off && Q.rec)
        rn_off();
}
void q_rec_shift(int t, int from, int by)
{
    int c;
    if (t < 0 || t >= FD_NT || !RN[t].c1)
        return;
    c = RN[t].c1 - 1;
    /* the clip the player held before and the chosen clip before follow their clips, as the player and the chosen clip do (row_head, row_index):
     * the player's row taken out, it would have stopped; the chosen clip's taken out, it stays where it was, on the clip that moved up (E, 392) */
    if (RN[t].was >= 0 && RN[t].was < FD_NC) {
        if (by < 0 && RN[t].was == from + by)
            RN[t].was = -1;
        else if (RN[t].was >= from)
            RN[t].was = (int8_t)(RN[t].was + by >= 0 && RN[t].was + by < FD_NC ? RN[t].was + by : -1);
    }
    if (RN[t].wq >= 0 && RN[t].wq < FD_NC) {            /* .. and the wait kept with it, as row_head moves a wait (501) */
        if (by < 0 && RN[t].wq == from + by)
            RN[t].wq = -1;
        else if (RN[t].wq >= from)
            RN[t].wq = (int8_t)(RN[t].wq + by >= 0 && RN[t].wq + by < FD_NC ? RN[t].wq + by : -1);
    }
    if (RN[t].sel0 >= from && RN[t].sel0 + by >= 0 && RN[t].sel0 + by < FD_NC)
        RN[t].sel0 = (uint8_t)(RN[t].sel0 + by);
    if (c < from || c >= FD_NC)
        return;
    if (c + by < 0 || c + by >= FD_NC) {                /* (off the session's rows: no clip of it any more) */
        rn_end_now(t);
        return;
    }
    RN[t].c1 = (int8_t)(RN[t].c1 + by);
}
void q_rec_forget(void) { rn_reset(); }
int q_rec_ending(void) { return g_recend >= 0; }
int q_count_on(void) { return g_cin_end != 0; }
static void rn_began(int t, int64_t at)                 /* (start_head: its own clip begins, the first time; a bake's run is none of it: D, 392) */
{
    if (!RN[t].c1 || Q.tr[t].clip != RN[t].c1 - 1 || BAKING(t))
        return;
    if (RN[t].t0 < 0)
        RN[t].t0 = at, RN[t].max = -1;
    else if (Q.rec)                                     /* its playhead started again (PLAY a 2, a sequencer or a kit put on: q_restart): it ends first, cut to its
                                                         * bars, and Record with it (B2, 392). A launch of it does nothing while it records (q_launch_at) */
        rn_off();
    else
        rn_end_now(t);
}
void q_rec_end(int at_bar)
{
    int t, any = 0;
    int64_t last = -1;
    if (at_bar && Q.playing) {                          /* each on its own clip's coming bar line; Record off on the last of them */
        if (RT.st == 2) {                               /* (onto the timeline: on its own next bar line, the end of the bar it is in: 616) */
            RT.end16 = RT.at + RT.len;
            last = g_anext + (int64_t)(RT.end16 - Q.apos - 1) * FD_STEP, any = 1;
        } else
            rt_end_now();                               /* (never begun: nothing of it) */
        for (t = 0; t < FD_NT; t++)
            if (RN[t].c1) {
                const fd_play *p = &Q.tr[t];
                if (RN[t].t0 >= 0) {
                    const int64_t bar = rn_barlen(t), d = Q.tick - RN[t].t0;
                    RN[t].end = bar > 0 ? RN[t].t0 + (d + bar - 1) / bar * bar : Q.tick;
                } else                                  /* (never begun: it ends where it would begin) */
                    RN[t].end = p->queued == RN[t].c1 - 1 && p->qtick > Q.tick ? p->qtick : Q.tick;
                last = RN[t].end > last ? RN[t].end : last, any = 1;
            }
        g_recend = any ? last : q_quant();
        return;
    }
    g_recend = -1;
    rt_end_now();
    for (t = 0; t < FD_NT; t++)
        rn_end_now(t);
}
static void rn_stopped(void)
{
    int t, any = g_recend >= 0 || RT.st;
    rt_end_now();
    for (t = 0; t < FD_NT; t++)
        any |= RN[t].c1 != 0, rn_end_now(t);
    if (any && Q.rec)
        rn_off();
    g_recend = -1;
}
int q_rec_slot(int t, int *waits)
{
    const fd_play *p;
    int c = -1;
    if (waits)
        *waits = 0;
    if (t < 0 || t >= FD_NT)
        return -1;
    p = &Q.tr[t];
    if (RN[t].c1)
        c = RN[t].c1 - 1;
    else if (Q.rec && Q.playing && p->clip >= 0 && p->clip < FD_NC && P.t[t].seq != SQ_TUMBLE && P.t[t].type != TY_AUDIO && q_armed(t))
        c = p->clip;                                    /* a clip that was there, written into (the transport's Record, the Move's) */
    if (waits)
        *waits = c >= 0 && (RN[t].c1 ? RN[t].end >= 0 : g_recend >= 0);
    return c;
}
/* each stretch, before the playheads move: a recording's end on its bar line, Record's end, and a new clip whose player leaves it */
static void rn_before(int64_t t1)
{
    int t, any = 0, left = 0;
    int64_t at = Q.tick + 1;
    for (t = 0; t < FD_NT; t++)                         /* its speed changed by any way no command saw (a mapping): it ends now, cut at the speed it had (F, 394) */
        if (RN[t].c1 && P.t[t].clip[RN[t].c1 - 1].speed != RN[t].speed)
            rn_end_now(t), any = 1;
    for (t = 0; t < FD_NT; t++)
        if (RN[t].c1 && RN[t].end >= 0 && RN[t].end < t1) {
            if (RN[t].t0 < 0)
                rn_end_now(t);
            else
                rn_cut(t, rn_bars(t, RN[t].end)), RN[t].c1 = 0, RN[t].end = -1;     /* (the whole bars from its start to its line) */
        }
    if (g_recend >= 0 && g_recend < t1) {
        rn_off();
        return;
    }
    for (t = 0; t < FD_NT; t++) {
        const fd_play *p = &Q.tr[t];
        const int c = RN[t].c1 - 1;
        if (!RN[t].c1)
            continue;
        if (RN[t].t0 >= 0 && p->clip == c && p->queued != -1 && p->queued != c && p->qtick < t1)
            rn_cut(t, rn_bars(t, p->qtick)), RN[t].c1 = 0, RN[t].end = -1, any = 1, at = p->qtick;     /* left on this stretch for another clip or a stop: the bars begun
                                                                                                         * then; Record goes off then, the others cut there too */
        else if (p->clip != c && p->queued != c)
            rn_end_now(t), any = 1;
        left |= RN[t].c1 != 0;
    }
    if ((any && Q.rec) || (left && !Q.rec))             /* (Record gone off by any other way: none is left growing, 383) */
        rn_off_at(at);
}
/* .. and after: the furthest step reached, and a bar more where the playhead has come into the last one, as far as CLIP_SPAN lets a clip reach */
static void rn_after(int t)
{
    const fd_play *p = &Q.tr[t];
    fd_clip *cl;
    if (!RN[t].c1 || RN[t].t0 < 0 || p->clip != RN[t].c1 - 1 || !p->started)
        return;
    cl = &P.t[t].clip[p->clip];
    if (p->pos > RN[t].max)
        RN[t].max = p->pos;
    if (p->pos >= cl->len - 16 && m_clip_start(cl) + cl->len + 16 <= FD_NS) {
        cl->len = (uint16_t)(cl->len + 16);
        m_clip_fit(cl);
        fd_touch_clip(t, p->clip);
    }
}
void q_rec_pass(void)
{
    g_rpass = g_rpass % 65535 + 1;
    memset(g_rkept, 0, sizeof g_rkept);
}
/* track t still plays a slot of its timeline's own that no item plays any more (a recording undone: it stops at its launch time): nothing is written
 * into it, or the slot would be in use again with no item of its own (687) */
int q_own_gone(int t) { return Q.tr[t].clip >= FD_NC && Q.tr[t].clip < FD_NCA && !P.t[t].clip[Q.tr[t].clip].used; }
static int rec_ok(int t)
{
    const fd_play *p = &Q.tr[t];
    return Q.rec && Q.playing && p->clip >= 0 && !q_own_gone(t) && p->started && P.t[t].seq != SQ_TUMBLE && P.t[t].type != TY_AUDIO && q_armed(t);
}
static int g_rlost, g_rlostp;                           /* the passes with notes lost for want of a clip of their own, and the last of them (617); and what else is told as they are (RL_*) */
int q_rec_lost(void) { return g_rlost; }
static int g_rlwhy;                                     /* .. and why the last of them was (RL_*: 691) */
int q_rec_lost_why(void) { return g_rlwhy; }
static void rec_lost(int why, int again)               /* again: also where this pass was told of already */
{
    if (g_rlostp != g_rpass || again) {
        if (why != RL_ITEMS)                            /* (a row found full is no pass's: notes lost in this one are still told, 813) */
            g_rlostp = g_rpass;
        g_rlwhy = why, g_rlost++;                       /* (the reason first: who sees the count go up finds it there) */
    }
}
/* A note recorded into an item of the timeline that plays a session clip (the arranger on the Move, engine work 2: 615): the item is made its own
 * first, as ARR_EDIT 6 makes it, and its player goes on in the copy from where it is, so the session clip and the other items linked to it stay as they
 * were. One step of undo with the pass's notes. With no slot free for the copy it cannot be: 0, the note is not written, and
 * that is told once a pass (617) */
static int rec_own(int t)
{
    fd_play *p = &Q.tr[t];
    fd_tline *tl = &P.t[t].tl;
    const int i = m_arr_at(tl, Q.apos);
    int own;
    if (!fol(t) || p->clip < 0 || p->clip >= FD_NC || i < 0 || tl->arr[i].clip != p->clip)
        return 1;
    if (m_own_slot(tl, P.t[t].clip) < 0) {
        rec_lost(RL_ROOM, 0);                           /* (told once a pass: 617) */
        return 0;
    }
    u_push_arr_rec(t, g_rpass);
    u_push_rec(t, m_own_slot(tl, P.t[t].clip), g_rpass);     /* (the slot the copy takes, as it was, by a step of its own joined to the pass: so m_own_copy keeps
                                                           it no second time, 595) */
    own = m_own_copy(tl, P.t[t].clip, p->clip);
    u_own_seal(1);
    g_rkept[t][own >> 6] |= 1ull << (own & 63);
    tl->arr[i].clip = (uint8_t)own;
    if (X[t].pre_c == p->clip)
        X[t].pre_c = own;                               /* (the copy goes on as the clip did: early notes sent ahead are its own, 812) */
    p->clip = (int8_t)own;
    fd_touch_clip(t, own);
    Q.touched_arr |= (uint16_t)(1u << t);
    return 1;
}
static void rec_kept(int t, int c)                      /* that clip as it was, kept for undo before the pass's first write into it */
{
    if (c >= 0 && c < FD_NCA && !(g_rkept[t][c >> 6] >> (c & 63) & 1)) {
        g_rkept[t][c >> 6] |= 1ull << (c & 63);
        u_push_rec(t, c, g_rpass);                      /* (a new clip being recorded: the step's shape is the recording's when undone, 453) */
    }
}
static void rec_take(int t, int pitch, int vel)
{
    fd_play *p = &Q.tr[t];
    int k;
    if (!rec_own(t))
        return;
    rec_kept(t, p->clip);
    {
            fd_clip *c = &P.t[t].clip[p->clip];
            const int a = m_clip_start(c);
            int64_t off = Q.tick - X[t].cur_t;
            int s = X[t].cur, micro;
            if (off > X[t].dur / 2) {
                s = a + p->pos;
                off -= X[t].dur;
                if (!by_hand(t, p->clip, s, X[t].cur_t + X[t].dur))
                    memset(X[t].skm, 0, sizeof X[t].skm);
                X[t].skip = s, X[t].skip_at = X[t].cur_t + X[t].dur, X[t].skip_c = p->clip, X[t].skm[(pitch & 127) >> 5] |= 1u << (pitch & 31);
            }
            micro = (int)(off / FD_MICRO);
            micro = g_recq ? 0 : micro < -23 ? -23 : micro > 23 ? 23 : micro;
            if (P.t[t].type == TY_KIT) {                /* a kit's pad: the step holds the pitch it was struck at, its own or another */
                const uint32_t sid = P.t[t].slot[(pitch - 36) & (FD_NPAD - 1)].sid;
                if (g_semis) m_lock_set(c, s, sid, PS_PITCH, (float)g_semis);
                else m_lock_del(c, s, sid, PS_PITCH);
            }
            if ((k = m_note_add(c, s, pitch, vel, FD_SUB, micro)) >= 0) {
                m_shape_set(&c->n[k], -1, 0);           /* (one that is played is plain, where a shaped one was too: 809) */
                for (k = 0; k < 8; k++)
                    if (!R[k].on) {
                        R[k].on = 1, R[k].t = t, R[k].c = p->clip, R[k].step = s, R[k].pitch = (uint8_t)pitch, R[k].tick = Q.tick;
                        break;
                    }
            }
            st_mark();
    }
}
static void rec_let(int t, int pitch)
{
    int k;
    for (k = 0; k < 8; k++)
        if (R[k].on && R[k].t == t && R[k].pitch == pitch) {        /* let go: now its length is known */
            fd_clip *c = &P.t[t].clip[R[k].c];
            const int unit = FD_SPEED_TICKS[c->speed & 7] / FD_SUB;
            int len = (int)((Q.tick - R[k].tick) / unit), i;
            len = len < 2 ? 2 : len > 64 * FD_SUB ? 64 * FD_SUB : len;
            for (i = 0; i < c->nn; i++)
                if (c->n[i].step == R[k].step && c->n[i].pitch == pitch)
                    c->n[i].len = (uint16_t)len;
            R[k].on = 0;
        }
}
/* The bend recorded (docs/M0-AUDIT.md 796): the pads' left column, a keyboard's wheel or the page's strip, into the clip's lane BEND, where a played note
 * would be written. The lane has one lock a step and plays in a line from each to the next, so a step is given what was heard as it began: from the step
 * the hand came in, to the one after it has let go and the pitch is back. A bend that came and went between two steps is kept too, its furthest point on
 * the nearer of them. While it goes on, the lane as it was before is what the hand lets go to (`was`), not what has just been written; a step written
 * a second time (the loop has come round) makes what was written the lane as it was */
static struct {
    uint8_t on, put[FD_NS / 8];                         /* put: the steps this bend has written */
    int16_t clip, step;                                 /* the step written last, and what is on it */
    float v, lo, hi;                                    /* .. and the lowest and the highest since */
    int64_t at, lo_at, hi_at;
    fd_clip was;                                        /* of the clip only its lane BEND, and its loop */
} BR[FD_NT];
static void br_was(int t, const fd_clip *c)
{
    fd_clip *w = &BR[t].was;
    const int mode = m_lmode_get(c, P.t[t].id_mix, MX_BEND);
    int i;
    memset(BR[t].put, 0, sizeof BR[t].put);
    for (w->nl = 0, i = 0; i < c->nl; i++)
        if (c->l[i].inst == P.t[t].id_mix && c->l[i].param == MX_BEND)
            w->l[w->nl++] = c->l[i];
    w->nlm = 1, w->lm[0].inst = P.t[t].id_mix, w->lm[0].param = MX_BEND, w->lm[0].mode = (uint8_t)(mode == LANE_TRIG ? LANE_GLIDE : mode);
}
static int br_held(int t, const fd_clip *c, int step, float frac, float *v)      /* where the lane as it was has it; 0: it has it nowhere, and it rests */
{
    fd_lock k[FD_NLM];
    uint8_t rel[FD_NLM];
    fd_clip *w = &BR[t].was;
    int n;
    w->la = c->la, w->len = c->len, w->pages = c->pages;
    n = m_lanes_at(w, step, frac, k, rel);
    *v = n && !rel[0] ? k[0].v : 0.5f;
    return n && !rel[0];
}
static void br_put(int t, fd_clip *c, int step, float v)
{
    if (!m_lock_set(c, step, P.t[t].id_mix, MX_BEND, v))
        return;                                         /* (no room for another: as a knob's) */
    if (m_lmode_get(c, P.t[t].id_mix, MX_BEND) == LANE_TRIG)
        m_lmode_set(c, P.t[t].id_mix, MX_BEND, LANE_GLIDE);
    BR[t].put[step >> 3] |= (uint8_t)(1 << (step & 7));
    fd_touch_clip(t, BR[t].clip);
}
static int br_next(const fd_clip *c, int step, int by) { const int a = m_clip_start(c), n = c->len < 1 ? 1 : c->len; return a + ((step - a + by) % n + n) % n; }
static void bend_rec(int t, int64_t t1)
{
    const fd_play *p = &Q.tr[t];
    const int s = X[t].cur, ok = rec_ok(t) && m_bends(&P.t[t]) && seq_of(t) == &Q_STEP && s >= 0 && s < FD_NS;
    const float now = md_hand(t, XS_BEND);              /* (where it is as this stretch begins; the hand's: a MIDI effect changes it on the way out, 806) */
    fd_clip *c;
    float f = 0, v;                                     /* f: how far the playhead is into its step as this stretch ends, as the lanes have it */
    int i;
    x_bend_lane(t, -1, 0);
    if (!BR[t].on && !(ok && md_bend_hand(t)))
        return;
    if (s >= 0 && p->clip >= 0 && p->clip < FD_NCA && P.t[t].clip[p->clip].dir == DIR_FWD && p->dir > 0 && X[t].dur > 0)
        f = (float)(t1 - X[t].cur_t) / (float)X[t].dur;
    if (BR[t].on && (!ok || p->clip != BR[t].clip)) {   /* Record off, the clock stopped, another clip: what was bent is let go on the next step */
        const fd_lock *l;
        int n;
        c = &P.t[t].clip[BR[t].clip];
        l = m_lock_get(c, BR[t].step, P.t[t].id_mix, MX_BEND), n = br_next(c, BR[t].step, 1);
        BR[t].on = 0;
        if (Q.playing && p->started && p->clip == BR[t].clip && s >= 0)     /* (this stretch's lane was read before that) */
            i = br_held(t, c, s, f, &v), x_bend_lane(t, i, v);
        if (l && l->v == BR[t].v && n != BR[t].step && !(BR[t].put[n >> 3] >> (n & 7) & 1))     /* (undone since: nothing) */
            br_held(t, c, n, 0, &v), br_put(t, c, n, v);
    }
    if (!BR[t].on) {
        if (!ok || !md_bend_hand(t) || !rec_own(t))
            return;
        rec_kept(t, p->clip);
        c = &P.t[t].clip[p->clip];
        br_was(t, c);
        BR[t].on = 1, BR[t].clip = p->clip, BR[t].step = (int16_t)s, BR[t].at = X[t].cur_t;
        br_held(t, c, s, f, &v);
        if (fabsf(now - v) < 0.01f)                     /* the hand has just come in: what this step began with (Record pressed in the middle of a bend: where it is) */
            br_held(t, c, s, 0, &v);
        else
            v = now;
        br_put(t, c, s, v);
        BR[t].v = v, BR[t].lo = BR[t].hi = now, BR[t].lo_at = BR[t].hi_at = Q.tick;
    }
    c = &P.t[t].clip[BR[t].clip];
    if (now < BR[t].lo) BR[t].lo = now, BR[t].lo_at = Q.tick;
    if (now > BR[t].hi) BR[t].hi = now, BR[t].hi_at = Q.tick;
    if (X[t].cur_t != BR[t].at) {                       /* the next step has begun */
        const float a = BR[t].v, up = BR[t].hi - (a > now ? a : now), down = (a < now ? a : now) - BR[t].lo;
        const float pk = up >= down ? BR[t].hi : BR[t].lo;
        const int64_t pat = up >= down ? BR[t].hi_at : BR[t].lo_at;
        const int far = (up > down ? up : down) > 0.05f, late = far && 2 * (pat - BR[t].at) >= X[t].cur_t - BR[t].at, was = BR[t].step;
        const int rests = !md_bend_hand(t) && (br_held(t, c, s, 0, &v), fabsf(now - v) < 0.01f);
        if (far && !late) {
            i = br_next(c, was, -1);
            if (!m_lock_get(c, i, P.t[t].id_mix, MX_BEND) && i != s)     /* (its first step's: nothing leads up to it from further back) */
                br_held(t, c, i, 0, &v), br_put(t, c, i, v);
            br_put(t, c, was, pk);
        }
        if (BR[t].put[s >> 3] >> (s & 7) & 1)
            br_was(t, c);
        if (rests && !late)
            br_held(t, c, s, 0, &v);
        else
            v = late ? pk : now;
        br_put(t, c, s, v);
        BR[t].step = (int16_t)s, BR[t].at = X[t].cur_t, BR[t].v = v, BR[t].lo = BR[t].hi = now, BR[t].lo_at = BR[t].hi_at = Q.tick;
        if (rests && !late)
            BR[t].on = 0;
    }
    i = br_held(t, c, s, f, &v), x_bend_lane(t, i, v);
}

void q_audition(int t, const fd_clip *c, int step, int pitch)    /* pitch: that note of the step alone (a kit's lane), or -1 for all of them */
{
    const int unit = FD_SPEED_TICKS[c->speed & 7] / FD_SUB;
    int i;
    for (i = 0; i < c->nn; i++)
        if (c->n[i].step == step && (pitch < 0 || c->n[i].pitch == pitch))
            push(1, Q.tick, t, (int)(c - P.t[t].clip), step, c->n[i].pitch, c->n[i].vel, c->n[i].len * unit, 0);
}

/* Whether track t hears MIDI from outside, from device src on channel ch (1..16), as Live's MIDI From and Monitor:
 * its source is that device or all of them, its channel that one or every one, and its monitor lets it in (IN
 * always, AUTO while it is the chosen track). Apart from that the project's control channel plays the chosen track.
 * An audio track has no notes to play */
static int hears(int t, int chosen, const char *src, int ch)
{
    const fd_track *k = &P.t[t];
    if (k->type == TY_AUDIO)
        return 0;
    if (!strcmp(src, FD_MIDI_FM1))                      /* the FM-1's jack: off unless a track chose it */
        return !strcmp(k->mfrom, src) && (!k->mi || k->mi == ch) && (k->mon == MON_IN || (k->mon == MON_AUTO && t == chosen));
    if (t == chosen && ch == (P.ctlch ? P.ctlch : 16))
        return 1;
    return (!k->mfrom[0] || !strcmp(k->mfrom, src)) && (!k->mi || k->mi == ch) && (k->mon == MON_IN || (k->mon == MON_AUTO && t == chosen));
}
/* Which device's key, on which channel, each track's key was put down by last. Its end goes there too, whatever is chosen or let in by then: it would stay down
 * there, and hold every later note of the clip's on that key (815) */
static uint32_t g_mkey[FD_NT][128];
static uint32_t mkey_of(const char *src, int ch)
{
    uint32_t h = 2166136261u ^ (uint32_t)ch;
    for (; *src; src++)
        h = (h ^ (uint8_t)*src) * 16777619u;
    return h | 1;
}
/* A note from outside the engine (a keyboard on the host's MIDI input, or one of the page's). chosen: the track the
 * player has chosen, or -1. src: the device it came from (FD_MIDI_MOVE: the Move's own socket). Every track that
 * hears it plays it */
void q_midi_in(int chosen, int st, int d1, int d2, const char *src)
{
    const int kind = st & 0xF0, ch = (st & 15) + 1, vel = kind == 0x90 ? d2 & 127 : 0;
    /* what the hand does besides notes (docs/M0-AUDIT.md 80): the pitch wheel, the mod wheel, pressure on the keys or on one of them */
    const int xs = kind == 0xE0 ? XS_BEND : kind == 0xB0 && (d1 & 127) == 1 ? XS_WHEEL : kind == 0xD0 || kind == 0xA0 ? XS_PRESS : -1;
    const int w14 = ((d2 & 127) << 7) | (d1 & 127);     /* (the wheel's middle is 8192, and is a half exactly: at rest there is no bend at all, 794) */
    const float xv = kind == 0xE0 ? (w14 > 8192 ? 0.5f + (float)(w14 - 8192) / 16382.0f : (float)w14 / 16384.0f) : (float)((kind == 0xD0 ? d1 : d2) & 127) / 127.0f;
    int t;
    if (kind == 0xB0 && (d1 & 127) == 11) {             /* expression, controller 11: kept for QUARTET's EXP point (9.17 #14) */
        for (t = 0; t < FD_NT; t++) {
            if (hears(t, chosen, src, ch))
                md_cc11_set(t, (float)(d2 & 127) / 127.0f);
        }
        return;
    }
    if (kind == 0xB0 && xs < 0) {                       /* any other controller: heard only by a MIDI effect from outside that asks for them (806) */
        for (t = 0; t < FD_NT; t++)
            if (hears(t, chosen, src, ch) && z_cc(t, d1 & 127, d2 & 127))
                Q.heard[t]++;
        return;
    }
    if (kind != 0x90 && kind != 0x80 && xs < 0)
        return;
    for (t = 0; t < FD_NT; t++) {
        const int on = hears(t, chosen, src, ch);
        if (xs < 0) {                                   /* a key */
            uint32_t *by = &g_mkey[t][d1 & 127];
            if (on && vel)
                *by = mkey_of(src, ch);
            else if (!vel && *by && *by == mkey_of(src, ch)) {
                *by = 0;
                if (!on && z_midi_down(t, d1 & 127))
                    g_from = ZF_MIDI, q_pad(t, d1 & 127, 0), g_from = ZF_PAD;
            }
        }
        if (on) {
            Q.heard[t]++;                               /* (its light on the page: a count that moves when MIDI comes in for it) */
            if (kind == 0xA0 && z_each(t)) {            /* (one key's pressure is its note's, where a MIDI effect takes each by itself: 807) */
                z_key_press(t, d1 & 127, d2 & 127);
                if (!(d2 & 127) && md_hand(t, XS_PRESS) > 0)
                    md_expr_set(t, XS_PRESS, 0);        /* (it was the track's, if the effect came while the key was down) */
            } else if (xs >= 0) md_expr_set(t, xs, xv);
            else g_from = ZF_MIDI, q_pad(t, d1 & 127, vel), g_from = ZF_PAD;
        }
    }
}
