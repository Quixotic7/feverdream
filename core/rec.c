/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* The recorder (docs/M0-AUDIT.md 29): sound written into an audio track's clip as it arrives.
 *
 * What it writes is one of four things: the input the host hands over (both sides as one, the left alone, the right
 * alone), or the engine's own mix as it stands before the master's level (resampling). One recording at a time, one
 * channel, into memory that was taken and cleared before the recording began (core/cmd.c, AUDIO_REC): this file runs
 * on the thread that makes the sound, and takes no memory, lets none go, and touches no file.
 *
 * While the clock runs a recording begins on a bar and ends on a bar, and its clip plays on from that very bar: the
 * sound is handed to the sampler where it lies, and the clip is launched, by the thread that makes the sound, in the
 * stretch of frames the bar falls in (the land, a command this file gives itself). While the clock stands it begins
 * and ends when it is told.
 *
 * What comes in through a converter is late by the time it gets here. The asker says by how many frames (lat): the
 * recording runs that much past its end, and its clip begins that far into the sound.
 *
 * Afterwards a thread that may take the time puts the recording away (the settle, again a command): a copy just its
 * size, stored where the host has files, takes the place of the long memory it was recorded in. Until then that
 * memory is the recorder's, lent to the sampler, and nobody else lets it go. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cmd.h"
#include "core.h"

static fd_rec R;
static const float *g_inl, *g_inr;      /* the host's input for the block being made; 0: none */
static const float *g_cl, *g_cr;        /* the same, for the stretch being made */
static const float *g_tl, *g_tr;        /* what comes into the track that records (RS_TRACK), for the stretch being made; 0: nothing */
void rc_feed(const float *l, const float *r) { g_tl = l, g_tr = r; }
static float g_peak;
static int g_count, g_landing;
static int64_t g_max;                   /* the tick a recording on the bar is ended at whatever is asked: sixteen bars */
static int g_tail;                      /* the frame the recording runs on to after its land */

const fd_rec *rc_get(void) { return &R; }
int rc_internal(void) { return g_landing; }
float rc_in_peak(void) { return g_peak; }
void rc_input(const float *l, const float *r) { g_inl = l, g_inr = r ? r : l; }

/* a recording begun (the command): buf is cap frames, cleared, and the recorder's from here. 0: one is going already */
int rc_start(int t, int c, int slot, int src, int lat, float *buf, int cap)
{
    if (R.state != RC_IDLE || !buf || cap < 1024)
        return 0;
    memset(&R, 0, sizeof R);
    R.t = t, R.c = c, R.slot = slot, R.src = src, R.buf = buf, R.cap = cap;
    R.lat = src == RS_MIX || src > RS_TRACK || (src == RS_TRACK && P.t[t].afrom > 2) || lat < 0 ? 0 : lat > FD_SR / 2 ? FD_SR / 2 : lat;       /* (only what comes through a converter is late) */
    R.end = -1;
    g_count = g_count % 99 + 1;
    R.name[0] = 'R', R.name[1] = 'E', R.name[2] = 'C', R.name[3] = ' ';
    R.name[4] = (char)(g_count >= 10 ? '0' + g_count / 10 : '0' + g_count), R.name[5] = (char)(g_count >= 10 ? '0' + g_count % 10 : 0), R.name[6] = 0;
    R.quant = Q.playing != 0;
    R.start = q_quant();                /* the next bar; the one the clock is on, if it is on one */
    R.state = R.quant ? RC_WAIT : RC_ON;
    return 1;
}

/* Onto a track's timeline (docs/M0-AUDIT.md 593). While the clock runs it waits for the timeline's next bar, which need not be the clock's: the playhead
 * may have been put anywhere; looked for again before each stretch, so a move of the playhead or of the loop meanwhile is followed. While the clock stands it
 * begins as the clock starts */
int rc_start_tl(int t, int slot, int src, int lat, float *buf, int cap)
{
    if (!rc_start(t, -1, slot, src, lat, buf, cap))
        return 0;
    R.quant = 1, R.state = RC_WAIT, R.go = !Q.playing, R.at = Q.apos;
    if (Q.playing)
        R.start = q_arr_bar(&R.at);
    return 1;
}
int rc_tl_on(void) { return R.c < 0 && (R.state == RC_ON || R.state == RC_END); }
int rc_cut(void)
{
    if (!rc_tl_on())
        return 0;
    R.end = -1;
    return 1;
}
int rc_tl(int t) { return rc_tl_on() && R.t == t && !R.rn; }      /* (what a render's own track holds there is heard, and rendered) */
int rc_tl_go(void) { return R.c < 0 && R.state == RC_WAIT && R.go; }
void rc_tl_began(void)
{
    if (!rc_tl_go())
        return;
    R.go = 0, R.state = RC_ON, R.start = Q.tick, R.at = Q.apos;
    q_arr_resync(R.t);                                  /* (its items are silent from here) */
}

/* A render (805; docs/mockups/arranger-move-tools/NOTES.md 3): the recording just begun is of the loop, once, from its start to its end, n sixteenths; nothing less is kept.
 * was: the clock ran before it, and goes on after it, round the loop; else it stops at the loop's end and the playhead goes back where it stood */
static int g_rendered, g_rnat, g_rnn;
void rc_render(int rn, int n, int was, int back)
{
    R.rn = rn, R.ln = n, R.was = was, R.back = back, R.bpm = P.bpm;
    fd_bars_name(R.at, R.at + n - 1, R.name, (int)sizeof R.name);
}
int rc_rendered(int *at, int *n)
{
    if (at) *at = g_rnat;
    if (n) *n = g_rnn;
    return g_rendered;
}
void rc_render_over(int laid)
{
    if (laid)
        g_rnat = R.at, g_rnn = R.ln, g_rendered++;
    if (laid && R.was)
        return;
    q_play(0);
    q_arr_seek16(R.back);
}

/* A scene for a station (808). What plays meanwhile is the play heads' alone: nothing of the project is changed, and what each played before is kept here */
static int8_t g_heads[FD_NT + 3];
static int g_scenes;
int rc_scenes(int more) { return g_scenes += more; }
static char g_brief[12], g_why[96];
void rc_scene_lost(const char *brief, const char *why) { snprintf(g_brief, sizeof g_brief, "%s", brief), snprintf(g_why, sizeof g_why, "%s", why); }
const char *rc_scene_why(const char **brief) { *brief = g_brief; return g_why; }
int rc_scene_on(void) { return R.sc && (R.state == RC_ON || R.state == RC_END); }
int rc_scene_out(int t) { return rc_scene_on() && R.t == t; }
int rc_scene(int t, int scene, int slot, int n, float *buf, int cap)
{
    const int was = Q.playing, back = Q.apos;
    int i;
    if (R.state != RC_IDLE || !buf)
        return 0;
    q_play(0);                                          /* (what waited to start is what plays: as Stop does) */
    if (!rc_start(t, scene, slot, RS_MIX, 0, buf, cap))
        return 0;
    rc_scene_lost("", "");
    R.sc = scene + 1, R.ln = n, R.was = was, R.back = back, R.bpm = P.bpm;
    if (P.scene[scene][0]) snprintf(R.name, sizeof R.name, "%s", P.scene[scene]);
    else snprintf(R.name, sizeof R.name, "SCENE %d", scene + 1);
    for (i = 0; i < FD_NT + 3; i++) {
        fd_play *p = i < FD_NT ? &Q.tr[i] : &Q.sx[i - FD_NT];
        const fd_clip *c = i < FD_NT ? &P.t[i].clip[scene] : &P.sclip[i - FD_NT][scene];
        g_heads[i] = p->clip, p->queued = -1, p->clip = (int8_t)(c->used && !m_clip_empty(c) ? scene : -1);
    }
    q_play(1);
    R.start = Q.tick, R.end = Q.tick + (int64_t)n * FD_STEP;
    return 1;
}
void rc_scene_over(int kept)
{
    const int on = kept && R.was;
    int i;
    q_play(0);
    for (i = 0; i < FD_NT + 3; i++) {
        fd_play *p = i < FD_NT ? &Q.tr[i] : &Q.sx[i - FD_NT];
        p->clip = g_heads[i], p->queued = -1;
    }
    q_arr_seek16(R.back);
    if (on)
        q_play(1);
}
static void scene_step(int64_t t1)                      /* it ends on its last bar line, or is none: stopped, begun again, the tempo changed or Record switched on, on a page */
{
    int ok;
    if (R.state != RC_ON)
        return;
    ok = Q.playing && q_grid0() == R.start && P.bpm == R.bpm && !Q.rec && !Q.arec && R.n + 64 <= R.cap;
    if (ok && R.end >= t1)
        return;
    if (ok && R.n >= 64)
        R.sound_n = R.n, R.state = RC_DONE;
    else
        ok = 0, rc_drop();
    rc_scene_over(ok);
}

/* A recording into a kit's pad (docs/M0-AUDIT.md 98) keeps no bars: it begins as it is asked for and ends as it is told */
void rc_free(void)
{
    if (R.state == RC_WAIT || R.state == RC_ON)
        R.quant = 0, R.state = RC_ON;
}

/* asked to end. 0: nothing is being recorded. 1: it ends at the coming bar. 2: it is to be landed now, by the asker.
 * 3: it had not begun, and is dropped */
int rc_stop(void)
{
    if (R.state == RC_WAIT) {
        rc_drop();
        return 3;
    }
    if (R.state != RC_ON && R.state != RC_END)
        return 0;
    if (R.sc) {                                         /* (a scene is whole or none) */
        rc_drop();
        return 3;
    }
    if (R.rn) {                                         /* (a render ends at the loop's end, or is none) */
        R.end = -1;
        return 2;
    }
    if (R.c < 0 && Q.playing) {
        int at;
        R.end = q_arr_bar(&at), R.state = RC_END;
        if (R.end <= R.start)                           /* (asked to end on the very bar it began) */
            R.end = R.start + FD_BAR;
        return 1;
    }
    if (R.quant && Q.playing) {
        const int64_t bars = (Q.tick - R.start) / FD_BAR + 1;
        R.end = R.start + bars * FD_BAR, R.state = RC_END;
        return 1;
    }
    R.end = -1;
    return 2;
}

/* Let go of whatever is being recorded: nothing of it reaches the project. The memory is still the recorder's, and
 * the settle lets it go */
void rc_drop(void)
{
    if (R.state == RC_IDLE)
        return;
    R.dead = 1, R.sound_n = 0, R.state = RC_DONE;
}

/* the land has put the recording in its clip (sound_n frames of it, the latency's tail among them), or found it
 * could not (0) */
void rc_landed(int sound_n)
{
    if (sound_n <= 0) {
        rc_drop();
        return;
    }
    R.sound_n = sound_n;
    if (sound_n > R.n)                                  /* what its last step has past the recording, and the few frames past that: silence (the memory need not have been cleared, 593) */
        memset(R.buf + R.n, 0, sizeof(float) * (size_t)((sound_n > R.cap ? R.cap : sound_n) - R.n));
    memset(R.buf + (sound_n > R.cap ? R.cap : sound_n), 0, sizeof(float) * 4);
    g_tail = R.n + R.lat > R.cap ? R.cap : R.n + R.lat;
    R.state = g_tail > R.n ? RC_TAIL : RC_DONE;
}

/* the settle: the long memory, which is the caller's to let go, and the recorder is free for the next */
float *rc_take(void)
{
    float *b = R.buf;
    memset(&R, 0, sizeof R);
    return b;
}

static void land(int64_t at)
{
    fd_cmd k;
    memset(&k, 0, sizeof k);
    k.op = FC_AUDIO_REC, k.t = (int16_t)R.t, k.c = (int16_t)R.c, k.dv = -1, k.pad = -1, k.a = 4;
    R.end = at;
    g_landing = 1;
    fd_cmd_apply2(&k, 0, 0, 0, 0);
    g_landing = 0;
    if (R.state == RC_ON || R.state == RC_END)          /* it was refused: nothing is left recording for ever */
        rc_drop();
    if (R.c < 0 && at >= 0 && !R.rn)
        q_arr_landed(R.t);                              /* (what it made lies behind the playhead) */
    if (R.rn)
        rc_render_over(!R.dead);
}

/* Before each stretch of frames is made (seq.c): t1 is the tick the stretch ends at, at how far into the block it
 * begins. A recording that waits for its bar begins in the stretch the bar falls in, and one that ends on a bar
 * lands in the stretch that bar falls in, before the clips launched on that bar begin */
void rc_step(int64_t t1, int at)
{
    g_cl = g_inl ? g_inl + at : 0, g_cr = g_inr ? g_inr + at : 0;
    if (R.sc) {
        scene_step(t1);
        return;
    }
    if (R.c < 0 && R.state != RC_IDLE) {                /* onto a timeline (593) */
        int64_t w;
        switch (R.state) {
        case RC_WAIT:
            if (R.go) {
                if (Q.playing)
                    rc_tl_began();
                else if (!q_counting())                 /* the count-in was called off */
                    rc_drop();
            } else if (!Q.playing)
                rc_drop();
            else if ((R.start = q_arr_bar(&R.at)) < t1) {
                R.state = RC_ON;
                q_arr_resync(R.t);
            }
            break;
        case RC_ON:
        case RC_END:
            w = q_arr_wrap(t1);                         /* the loop's end ends it, and it is heard as the loop comes round */
            if (R.n + 64 > R.cap || !Q.playing || (R.rn && ((int)P.loop_a != R.at || (int)P.loop_n != R.ln || P.bpm != R.bpm)))      /* (the loop or the tempo changed under a render, on a page: it is none) */
                land(-1);
            else if (w >= 0 && w > R.start && (R.state == RC_ON || w <= R.end))
                land(w);
            else if (R.state == RC_END && R.end < t1)
                land(R.end);
            break;
        default:
            break;
        }
        return;
    }
    switch (R.state) {
    case RC_WAIT:
        if (!Q.playing)
            rc_drop();                                  /* the clock was stopped before its bar came */
        else if (R.start < t1)
            R.state = RC_ON, g_max = R.start + (int64_t)(FD_NS / 16) * FD_BAR;
        break;
    case RC_ON:
    case RC_END:
        if (R.n + 64 > R.cap || (R.quant && !Q.playing))    /* the memory is full, or the clock was stopped under it: it ends here */
            land(-1);
        else if (R.state == RC_END && R.end < t1)
            land(R.end);
        else if (R.quant && g_max < t1)
            land(g_max);
        break;
    default:
        break;
    }
}

static void ring_write(const float *l, const float *r, int n);
/* After the mix of a stretch is made, before the master's level (dsp.c): n frames of it. The input's level is
 * always measured, so a page can show it before anything is recorded */
void rc_tap(const float *l, const float *r, int n)
{
    const float *a = R.src == RS_MIX ? l : R.src == RS_RIGHT ? g_cr : g_cl, *b = R.src == RS_MIX ? r : R.src == RS_LEFT ? g_cl : g_cr;
    int i;
    if (R.src == RS_TRACK) {                            /* the track's own input: the mix, or what dsp.c handed over for this stretch */
        const int mix = P.t[R.t & (FD_NT - 1)].afrom == AF_MIX;
        a = mix ? l : g_tl, b = mix ? r : g_tr;
    } else if (R.src > RS_TRACK || (R.sc && g_tl))      /* a track as it left its fader; a scene, before the master's effects (x_mix, 808) */
        a = g_tl, b = g_tr;
    g_tl = g_tr = 0;
    ring_write(l, r, n);
    if (g_cl) {
        float pk = g_peak * 0.996f;
        for (i = 0; i < n; i++) {
            const float x = g_cl[i] < 0 ? -g_cl[i] : g_cl[i], y = g_cr[i] < 0 ? -g_cr[i] : g_cr[i];
            if (x > pk) pk = x;
            if (y > pk) pk = y;
        }
        g_peak = pk;
    } else
        g_peak = 0;
    if (R.state == RC_ON || R.state == RC_END || R.state == RC_TAIL) {
        const int to = R.state == RC_TAIL ? g_tail : R.cap, m = R.n + n > to ? to - R.n : n;
        if (a && b)
            for (i = 0; i < m; i++)
                R.buf[R.n + i] = (a[i] + b[i]) * 0.5f;
        else if (m > 0)                                 /* with no input handed over it is silence */
            memset(R.buf + R.n, 0, sizeof(float) * (size_t)m);
        R.n += m > 0 ? m : 0;
        if (R.state == RC_TAIL && R.n >= g_tail)
            R.state = RC_DONE;
    }
}

/* Grab (docs/DESIGN.md 10, docs/M0-AUDIT.md 99): what the engine played is always kept, in a ring the host gave, both
 * sides, as it stands before the master's level. The thread that makes the sound writes it; a thread that may take the
 * time copies the last bars out of it into memory of its own, far enough behind the writing that nothing it reads is
 * being written */
static float *g_ring;
static int g_rcap;
static volatile int g_rw;
static volatile int64_t g_rtot;
void rc_ring(float *mem, int frames) { g_ring = mem, g_rcap = mem ? frames : 0, g_rw = 0, g_rtot = 0; }
static void ring_write(const float *l, const float *r, int n)
{
    int w = g_rw, i;
    if (!g_ring)
        return;
    for (i = 0; i < n; i++) {
        g_ring[2 * w] = l[i], g_ring[2 * w + 1] = r[i];
        if (++w == g_rcap)
            w = 0;
    }
    g_rw = w, g_rtot += n;
}
/* the last bars of it, as a sound of two channels from malloc (the right's frames after the left's and four more).
 * Fewer bars when that many are not kept. Returns how many bars, 0: none, with *pcm 0 */
int rc_grab(int bars, float **pcm, int *frames)
{
    const double bf = (double)FD_SR * 240.0 / (double)(P.bpm < 20 ? 20 : P.bpm);
    const int w = g_rw, back = Q.playing ? (int)((double)((FD_BAR - (q_quant() - Q.tick) % FD_BAR) % FD_BAR) / (double)FD_BAR * bf) : 0;
    const int64_t have = g_rtot;
    float *d;
    int n, a, i;
    *pcm = 0, *frames = 0;
    if (!g_ring)
        return 0;
    bars = bars >= 8 ? 8 : bars >= 4 ? 4 : bars >= 2 ? 2 : 1;
    for (;; bars /= 2) {
        n = (int)(bf * bars + 0.5);
        if (n + back <= g_rcap - 8192 && n + back <= have)
            break;
        if (bars == 1)
            return 0;
    }
    if (n < 64 || !(d = malloc(sizeof(float) * (size_t)(n + 4) * 2)))
        return 0;
    a = ((w - back - n) % g_rcap + g_rcap) % g_rcap;
    for (i = 0; i < n; i++) {
        d[i] = g_ring[2 * a], d[n + 4 + i] = g_ring[2 * a + 1];
        if (++a == g_rcap)
            a = 0;
    }
    for (i = 0; i < 64; i++) {                          /* its two ends let down over a millisecond: a loop cut at a bar does not click */
        const float g = (float)i / 64.0f;
        d[i] *= g, d[n + 4 + i] *= g, d[n - 1 - i] *= g, d[2 * n + 3 - i] *= g;
    }
    memset(d + n, 0, sizeof(float) * 4), memset(d + 2 * n + 4, 0, sizeof(float) * 4);
    *pcm = d, *frames = n;
    return bars;
}

/* What is plugged in, as far as the host can tell (the Move's surface says: docs/M0-AUDIT.md 32). which 0: the way
 * out, 1 a jack is in, 0 the machine's own speaker plays. which 1: the way in, 1 a line is plugged, 0 the machine's own
 * microphone listens. -1: not known. A speaker beside a microphone howls when the input is let into a track */
static int g_jack[2] = { -1, -1 };
void rc_jack_set(int which, int v) { g_jack[which & 1] = v < 0 ? -1 : v != 0; }
int rc_jack(int which) { return g_jack[which & 1]; }
int rc_in(const float **l, const float **r) { *l = g_cl, *r = g_cr; return g_cl != 0; }
/* the block is made: its input is not the next block's */
void rc_block_end(void) { g_inl = g_inr = 0; }
