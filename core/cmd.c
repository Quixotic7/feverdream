/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* The command layer (cmd.h, cmd.def, docs/M0-AUDIT.md 5.2): the one function through which the project is changed
 * from outside the core. Each case below is what the browser shim's call of the same purpose used to do itself. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cmd.h"
#include "cmd_int.h"
#include "quartet.h"
#include "strum.h"
#include "core.h"
#include "elasti.h"
#include "evil.h"
#include "badrec.h"
#include "brackish.h"
#include "june.h"
#include "multi.h"

char *st_delta_text(const fd_project *p, const fd_dirty *d, uint32_t rev, size_t *n);      /* store.c */

void (*fd_cmd_tap)(const fd_cmd *c, const void *blob, int nblob);

static const struct { uint16_t op; uint8_t needs; const char *name, *doc; } DEF[] = {
#define FD_CMD(name, num, needs, rc, doc) { num, needs, #name, doc },
#include "cmd.def"
#undef FD_CMD
};
#define NDEF ((int)(sizeof DEF / sizeof DEF[0]))

static uint32_t g_rev;
static fd_dirty g_dirty;
static int g_touched;
volatile int fd_host_fm1;                       /* (core.h) */
volatile int fd_fm1_link;                       /* (core.h) */

__attribute__((weak)) void fd_host_sounds(void) {}
__attribute__((weak)) void fd_host_track_sounds(int t) { (void)t; }
__attribute__((weak)) int fd_host_slot_waiting(int t, int slot) { (void)t, (void)slot; return 0; }       /* 1: a place's sound is named and not read yet (565) */
__attribute__((weak)) void fd_host_slot_sound(int t, int slot) { (void)t, (void)slot; }       /* one place's sound, from what the project now says it holds */
__attribute__((weak)) void fd_host_log(const char *line) { (void)line; }
__attribute__((weak)) const char *fd_host_log_path(void) { return 0; }
/* a host without files: a path is a path, nothing is stored, nothing is deleted (core.h; the real ones are core/sounds.c) */
__attribute__((weak)) int fd_host_file(const char *ref, char *out, int cap)
{
    if (!ref || !ref[0] || !strncmp(ref, "builtin:", 8) || !strncmp(ref, "page:", 5) || !strncmp(ref, "proj:", 5) || !strncmp(ref, "drum:", 5))
        return 0;
    snprintf(out, (size_t)cap, "%s", ref);
    return 1;
}
__attribute__((weak)) int fd_host_keep2(const char *name, const float *pcm, const float *pcmr, int frames, char *ref, int cap) { (void)name, (void)pcm, (void)pcmr, (void)frames, (void)ref, (void)cap; return 0; }
__attribute__((weak)) int fd_host_keep(const char *name, const float *pcm, int frames, char *ref, int cap) { (void)name, (void)pcm, (void)frames, (void)ref, (void)cap; return 0; }
__attribute__((weak)) int fd_host_clean(char (*names)[64], int n) { (void)names, (void)n; return 0; }

static int def_of(int op)
{
    int i;
    for (i = 0; i < NDEF; i++)
        if (DEF[i].op == op)
            return i;
    return -1;
}
const char *fd_cmd_name(int op) { const int i = def_of(op); return i < 0 ? 0 : DEF[i].name; }
const char *fd_cmd_doc(int op) { const int i = def_of(op); return i < 0 ? 0 : DEF[i].doc; }
uint32_t fd_rev(void) { return g_rev; }
static uint32_t g_epoch = 1;                            /* 1 at launch; one more each time the project is replaced (488) */
uint32_t fd_epoch(void) { return g_epoch; }
void fd_dirty_take(fd_dirty *out)
{
    if (Q.touched_arr) {                                /* the sequencer wrote the session into the arrangement meanwhile */
        g_dirty.arr |= Q.touched_arr, Q.touched_arr = 0;
        g_rev++;
    }
    *out = g_dirty;
    memset(&g_dirty, 0, sizeof g_dirty);
}

char *fd_delta_text(size_t *n)
{
    fd_dirty d;
    int t, any;
    fd_dirty_take(&d);
    any = d.all || d.project || d.track || d.arr || d.sown[0] || d.sown[1] || d.sown[2];
    for (t = 0; t < FD_NT; t++)
        any |= FD_DIRTY_ANY(d, t) != 0;
    return any ? st_delta_text(&P, &d, g_rev, n) : 0;
}

static void touch_all(void) { g_dirty.all = 1, g_touched = 1; }
static int g_busy;
int fd_cmd_busy(void) { return g_busy; }
void fd_touch_all(void)
{
    if (!g_dirty.all)
        g_dirty.all = 1, g_rev++;
}
static void touch_project(void) { g_dirty.project = 1, g_touched = 1; }
/* does track a's sound reach track b? By where it is sent (outs), or by b taking its input from it (afrom) */
static int io_reaches(int a, int b)
{
    uint8_t seen = 0, todo = (uint8_t)(1u << a);
    int t, u;
    while (todo) {
        for (t = 0; !(todo >> t & 1); t++)
            ;
        todo &= (uint8_t)~(1u << t), seen |= (uint8_t)(1u << t);
        if (t == b)
            return 1;
        todo |= (uint8_t)(P.t[t].outs & ~seen & ~(1u << t));
        for (u = 0; u < FD_NT; u++)
            if (P.t[u].afrom == AF_TRACK + t && !(seen >> u & 1))
                todo |= (uint8_t)(1u << u);
    }
    return 0;
}
static void touch_track(int t) { g_dirty.track |= (uint8_t)(1u << t), g_touched = 1; }
void fd_touch_track(int t) { if (t >= 0 && t < FD_NT) touch_track(t); }
static void touch_clip(int t, int c);
static uint64_t g_owngone[FD_NT + 3];                  /* the own clips the command has let go, a bit each: their tracks' players are seen to when it is done (553) */
static uint32_t g_markhs[3][FD_NCA];                   /* (a strip's own clips too: 515) */
static uint32_t g_markh[FD_NT][FD_NCA];          /* each clip as it was when last kept for undo: its hash */
static void touch_arr(int t)                           /* (and its own clips: in use while an item plays them). t FD_NT + s: a strip's (515) */
{
    fd_clip *const cl = m_tclips(&P, t);
    const fd_tline *tl = m_tl(&P, t);
    int c;
    g_dirty.arr |= (uint16_t)(1u << t), g_touched = 1;
    for (c = FD_NC; c < FD_NCA; c++)
        if ((cl[c].used != 0) != (m_own_refs(tl, c) > 0)) {
            cl[c].used = (uint8_t)!cl[c].used, touch_clip(t, c);
            if (!cl[c].used)
                g_owngone[t] |= 1ull << (c - FD_NC);
        }
}
/* An item's own clip let go with its item is a clip deleted: a launch waiting on it is dropped, and where its track (or strip) plays it, or a slot
 * emptied before, and nothing else waits, the track stops at its launch time (the owner's answer 4; 533; clip-fuzz's seed 3165, 553). One that follows
 * its arrangement goes by its timeline instead (q_arr_resync) */
static void own_gone(void)
{
    int h, c;
    for (h = 0; h < FD_NT + 3; h++)
        for (c = FD_NC; g_owngone[h] && c < FD_NCA; c++) {
            const uint64_t bit = 1ull << (c - FD_NC);
            if (!(g_owngone[h] & bit))
                continue;
            g_owngone[h] &= ~bit;
            if (!m_tclips(&P, h)[c].used && !(P.afol >> h & 1))
                clip_player_leave(h, c);
        }
}
/* A strip's clip is reached by the track's own clip commands at t = FD_NT + s (its lane owner's address, 255): the
 * same handlers, its clip from SXCL and, where a handler asks the track for a default, a plain synth track's (SXTR) */
static fd_clip *SXCL(int t, int c) { return SXT(t) ? &P.sclip[t - FD_NT][(unsigned)c < FD_NCA ? c : 0] : &P.t[t].clip[c]; }     /* (its timeline's own clips too: 515) */
static fd_track *SXTR(int t)
{
    static fd_track none;
    static int ready;
    if (!SXT(t))
        return &P.t[t];
    if (!ready)
        m_track_init(&none, 0, TY_SYNTH), ready = 1;
    return &none;
}
static void touch_project(void);
static void touch_clip(int t, int c)
{
    if (SXT(t)) {                                       /* (a strip's clips are saved with the project's head; an own one, 16 to 79, is copied by its own mark: 515) */
        touch_project();
        if (c >= FD_NC && c < FD_NCA)
            g_dirty.sown[t - FD_NT] |= 1ull << (c - FD_NC);
    }
    else if (c >= 0 && c < FD_NCA) g_dirty.clip[t][c >> 6] |= 1ull << (c & 63), g_touched = 1;
}
/* a clip changed by the engine itself (a new clip grown or cut as it is recorded: 365). Outside a command it is a change of the project as a command's
 * is: the clients' count moves on and the project is marked for saving (Q12 f, docs/M0-AUDIT.md 391); st_mark is asked as a command would, so it marks
 * that clip alone, not the whole project, for the clients */
void fd_touch_clip(int t, int c)
{
    if (t < 0 || t >= FD_NT)
        return;
    touch_clip(t, c);
    if (!g_busy) {
        g_rev++;
        g_busy = 1, st_mark(), g_busy = 0;
    }
}
/* A new clip being recorded that command k is about to change, replace or take away ends first, cut to the bars it had begun, and Record with it
 * (BETA-18-REVIEW-6 Q2, docs/M0-AUDIT.md 383): nothing but the recording's own clip is ever cut. Which recording is the rule's (rec_rule.c, 497) */
static void rec_end_on(const fd_cmd *k) { rec_rule_end(k); }
/* A move of a track's mixer while the session is written into the arrangement (core.h, fd_apt): a point where the
 * timeline's clock is, and the lane's older points between the last one this take wrote and this one taken out, so a
 * second take over a stretch replaces the first */
static int g_alast[FD_NT + 3][MX_LMUTE + 1];           /* (a strip's too, FD_NT + s: 515) */
static void arr_take(void)
{
    int t, i;
    for (t = 0; t < FD_NT + 3; t++)
        for (i = 0; i <= MX_LMUTE; i++)
            g_alast[t][i] = -1;
}
static uint8_t g_uplay[FD_NT + 3];                      /* before an undo or redo: the clip each track and strip plays was a clip (517) */
static void touch_project(void);
static void session(int h)                              /* track (FD_NT + s strip) h plays its session from now on: a launch took it (517) */
{
    if (P.afol >> h & 1)
        q_arr_follow(h, 0), touch_project();
}
static void touch_view(int t)                           /* how its lanes show: a track's own values; a strip's, in the project's head, its timeline marked too (515) */
{
    if (t < FD_NT)
        touch_track(t);
    else
        touch_project(), g_dirty.arr |= (uint16_t)(1u << t);
}
static int arr_write(int t, int param, float v)        /* t: a track, or FD_NT + s a strip (515) */
{
    fd_tline *tl;
    float ap;
    int pos;
    int lane;
    if (!Q.arec || (P.afol >> t & 1) || !q_arr_pos(&ap) || param < 0 || param > MX_LMUTE)     /* (a track that plays its session: 517) */
        return 0;
    pos = (int)ap;
    tl = m_tl(&P, t);
    if ((lane = m_al_add(tl, 0, param)) < 0)            /* (its mixer's lane, made if it has none: 516) */
        return 0;
    if (g_alast[t][param] >= 0 && pos > g_alast[t][param] + 1)
        m_apt_clear(tl, lane, g_alast[t][param] + 1, pos);
    g_alast[t][param] = pos;
    if (!m_apt_set(tl, pos, lane, v))
        return 0;
    if (!tl->al[lane].show)                             /* a lane written to shows (folded or not, as the track is) */
        tl->al[lane].show = 1, touch_view(t);
    touch_arr(t);
    return 1;
}
static const fd_param *lane_param(int t, uint32_t inst, int param) { return m_lane_param(&P, t, inst, param); }
static uint32_t lane_inst(int t, uint32_t inst)         /* the mixer by its id is the mixer: inst 0 */
{
    return SXT(t) ? (inst == SX_MIX_INST(t - FD_NT) ? 0 : inst) : inst == P.t[t].id_mix ? 0 : inst;
}
static const char *const NO_LANE_ROOM = "A track has 16 lanes: delete one first";
/* a strip's lanes (515): its mixer's values as it has them, by the track's numbers. A return: its level (MX_LEVEL), pan (MX_PAN) and mute
 * (MX_LMUTE); the master: its level. id: the value of DV_SMIX0 + s, 0 the level, 1 a return's pan, 3 a return's mute; -1: none */
static int sx_lane_ok(int s, int param) { return param == MX_LEVEL || (s < 2 && (param == MX_PAN || param == MX_LMUTE)); }
static int sx_lane_of(int s, int id) { return id == 0 ? MX_LEVEL : s < 2 && id == 1 ? MX_PAN : s < 2 && id == 3 ? MX_LMUTE : -1; }

/* Undo is a journal of clips as they were. A clip is kept only if it has changed since it was last kept, so a
 * command that changes nothing leaves no step to undo. */
static uint32_t clip_hash(const fd_clip *c)
{
    const uint8_t *b = (const uint8_t *)c;
    uint32_t h = 2166136261u;
    size_t i;
    for (i = 0; i < sizeof *c; i++)
        h = (h ^ b[i]) * 16777619u;
    return h ? h : 1;
}
/* what the next step kept for undo is called, where the sender has a name for it (the Move's screen says what an
 * undo undid). It is the sender's own, not the command's: it does not cross a wire, and it lasts one command */
static const char *g_what, *g_name;
void fd_cmd_undo_name(const char *what) { g_what = what; }
/* every clip's kept mark forgotten, the tracks' and the strips' (after an undo, a scene's row, a project opened): the next edit
 * of any clip is a step of undo again. The strips' were never forgotten (BETA-18-REVIEW B1, docs/M0-AUDIT.md 290) */
static void marks_forget(void) { memset(g_markh, 0, sizeof g_markh), memset(g_markhs, 0, sizeof g_markhs); }
/* a strip's clip kept for undo as it is now, by a command that keeps its own step: its mark takes the clip as kept, as mark does, so the next
 * marked edit compares with what this step will give back (BETA-18-REVIEW-2 T1, docs/M0-AUDIT.md 315) */
static void sx_keep(const char *what, int s, int ci)
{
    s %= 3, ci = (unsigned)ci < FD_NCA ? ci : 0;
    u_push_sclip(what, s, ci);
    g_markhs[s][ci] = clip_hash(&P.sclip[s][ci]);
}
static void mark(int t, int c)
{
    const uint32_t h = clip_hash(SXCL(t, c));
    if (SXT(t)) {                                       /* a strip's: its own step of undo (255) */
        const int ci = (unsigned)c < FD_NCA ? c : 0;  /* (its timeline's own clips too: 515) */
        if (h != g_markhs[t - FD_NT][ci] || !u_newest_clip(t, ci))
            u_push_sclip(g_name ? g_name : "EDIT", t - FD_NT, ci), g_markhs[t - FD_NT][ci] = h;
        return;
    }
    if (h != g_markh[t][c] || !u_newest_clip(t, c))     /* (kept already as it is, and nothing since: the same step. With another step since, an edit folded into the old one would stay when that one's own undo came, 595) */
        u_push(g_name ? g_name : "EDIT", t, c), g_markh[t][c] = h;
    else if (g_name)
        u_rename(g_name, t, c);
}
/* a clip is about to be changed: kept for undo unless this goes on with a gesture already begun */
typedef struct { uint8_t t, clip; int16_t h; fd_arr a; } arr_one;      /* h: which of the held clips it plays, or -1 */
enum { AG_ROWS = FD_NT + 3, AG_HOLD = 64 };
static struct { int n, nc, base; arr_one g[AG_ROWS * FD_NARR]; struct { uint8_t t, c; char nm[12]; } of[AG_HOLD]; } g_ahold;      /* what ARR_GROUP 3 holds */
#define AG_PUT(a) ((a) == 4 || (a) == 6)                /* the two that lay it: over what is there, and with room made for it (720) */
static fd_clip g_aholdc[AG_HOLD];
/* What is copied and not yet pasted names its sound by its place, as every audio clip does; but an undo or a redo puts another sound in that place, or none, and the
 * copy, which is no part of the project, was not told: it pasted what the place held by then (640). So a copy whose place is changed under it keeps which sound it
 * meant, and a paste takes that one from wherever the project has it. Copies by number: 0 CLIP_HOLD's, then the copied scene's a track, then ARR_GROUP 3's */
typedef struct { uint8_t lost; int frames, rate; uint32_t mark; char path[160]; } held_snd;      /* lost: its place holds another sound now. mark: of some of the sound itself */
enum { HS_ROW = 1, HS_GRP = HS_ROW + FD_NT, HS_N = HS_GRP + AG_HOLD };
static held_snd g_hs[HS_N];
static int held_place(int i, int *t);                   /* the place copy i names, of track *t; -1: no copy, or it plays no sound */
static void snd_key(int t, int place, held_snd *o)
{
    const float *const x = d_sample_data(t, place);
    int i;
    memset(o, 0, sizeof *o);
    o->frames = d_sample_frames(t, place), o->rate = d_sample_rate(t, place), o->mark = 2166136261u;
    snprintf(o->path, sizeof o->path, "%s", P.t[t].slot[place].path);
    for (i = 0; x && i < 256 && o->frames > 0; i++) {   /* (a few of its samples: this is asked where the sound is made) */
        uint32_t w;
        memcpy(&w, &x[(int64_t)i * (o->frames - 1) / 255], sizeof w);
        o->mark = (o->mark ^ w) * 16777619u;
    }
}
static int snd_is(int t, int place, const held_snd *a)
{
    held_snd b;
    if (P.t[t].type != TY_AUDIO || strcmp(P.t[t].slot[place].path, a->path) || d_sample_frames(t, place) != a->frames)
        return 0;
    snd_key(t, place, &b);
    return b.rate == a->rate && b.mark == a->mark;
}
static void held_out(int t, int place)                  /* an undo or a redo is about to put another sound in that place */
{
    int i, ht;
    for (i = 0; i < HS_N; i++)
        if (!g_hs[i].lost && held_place(i, &ht) == place && ht == t && P.t[t].slot[place].path[0])
            snd_key(t, place, &g_hs[i]), g_hs[i].lost = 1;
}
static void held_in(int t, int place)                   /* .. and has: a copy that meant this one is at home again */
{
    int i, ht;
    for (i = 0; i < HS_N; i++)
        if (g_hs[i].lost && held_place(i, &ht) == place && ht == t && snd_is(t, place, &g_hs[i]))
            g_hs[i].lost = 0;
}
/* where the sound copy i means is: a place of track *t. -1: it plays none; -2: nowhere in the project any more */
static int held_src(int i, int *t)
{
    int p = held_place(i, t), j, k;
    if (p < 0 || !g_hs[i].lost)
        return p;
    for (j = -1; j < FD_NT; j++)                        /* (its own track first) */
        for (k = 0, p = j < 0 ? *t : j; k < 16; k++)
            if (snd_is(p, k, &g_hs[i])) {
                *t = p;
                return k;
            }
    return -2;
}
void cx_held_new(int from, int n)                       /* copies `from` on, n of them, are new ones: at home */
{
    int i;
    for (i = from; i < from + n && i < HS_N; i++)
        g_hs[i].lost = 0;
}
static unsigned held_au(int t)                          /* the places of track t whose sounds copies mean, a bit each: in use (390, 397, 604) */
{
    unsigned m = 0;
    int i, ht;
    for (i = 0; i < HS_N; i++) {
        const int p = held_src(i, &ht);
        if (p >= 0 && ht == t)
            m |= 1u << (p & 15);
    }
    return m;
}
static void edit(const fd_cmd *k, int t, int c)
{
    if (!(k->flags & FD_CF_CONT))
        mark(t, c);
    touch_clip(t, c);
}

/* Knob moves into the lanes (docs/ARRANGER-STRIPS-SPEC.md 7, audit 518): with Record on, the clock running and the project's knob moves going into the
 * lanes, a value of a track (or strip) h that follows its arrangement, turned or held, is written to its lane where the playhead is, a point each
 * sixteenth while it is held, by Touch (q_touch); no clip and no lock is written. Its lane made (and shown) if it has none. One step of undo a take:
 * from the first move to the let-go (LOCK_REC_END, LANE_TOUCH 0, Record off). 0: not written so (no such lane can be, or no room) */
static int lanes_rec(int h) { return P.rlanes && Q.rec && Q.playing && h >= 0 && h < FD_NT + 3 && (P.afol >> h & 1); }
static void rl_hold(int t, uint32_t inst, int param, float base);
static struct { int8_t on, dv, id; float base; } g_sxr[8];      /* a strip's values the hand turned into the lanes: put back as they were at the let-go (518) */
static int lane_take(int h, uint32_t inst, int param, float v, int dv, int id, float base)
{
    fd_tline *tl = m_tl(&P, h);
    int lane;
    inst = lane_inst(h, inst);
    if (!lanes_rec(h) || (inst ? !lane_param(h, inst, param) : param < 0 || param > MX_LMUTE || (SXT(h) && !sx_lane_ok(h - FD_NT, param))))
        return 0;
    if (!q_touching(h, inst, param)) {                  /* a take begins: its step of undo, its lane */
        if ((lane = m_al_find(tl, inst, param)) < 0 && tl->nal >= FD_NAL)
            return 0;
        u_push_arr(g_name ? g_name : "LANE POINT", h);
        if (lane < 0) {
            lane = m_al_add(tl, inst, param);
            if (inst)
                tl->al[lane].jump = (uint8_t)(lane_param(h, inst, param)->kind != K_CONT);
        }
        if (!tl->al[lane].show)
            tl->al[lane].show = 1, touch_view(h);
        if (h < FD_NT)                                  /* the device's own value comes back when the hand lets go, as a lock's recording does: the lane plays */
            rl_hold(h, inst ? inst : P.t[h].id_mix, id, base);
        else {
            int i;
            for (i = 0; i < 8 && g_sxr[i].on; i++)
                ;
            if (i < 8)
                g_sxr[i].on = 1, g_sxr[i].dv = (int8_t)dv, g_sxr[i].id = (int8_t)id, g_sxr[i].base = base;
        }
    }
    q_touch(h, inst, param, !inst && param == MX_LMUTE ? (v > 0.5f ? 1.0f : 0.0f) : v, 1);
    touch_arr(h);
    return 1;
}
/* Knob moves recorded as locks (docs/M0-AUDIT.md 110). With Record on and the track's clip playing, a value that can be
 * locked, turned, is locked on the step now playing, and heard at once: the device's own value moves with the hand. It
 * is the lock that was asked for, not another value for the device, so where the device stood before is kept here and
 * put back when the hand lets go (LOCK_REC_END) or Record goes off. A few at once: a hand holds a few knobs */
#define NRL 16
static struct { int8_t on, t; uint32_t inst; int16_t param; float base; } g_rl[NRL];
#define ELASTI(i) (P.t[i].type == TY_SYNTH && P.t[i].engine == EN_ELASTI)      /* an ELASTICAT reads sounds of its track's: the first sixteen places (docs/M0-AUDIT.md 103, 110) */
#define ZONES_T(i) (P.t[i].type == TY_SYNTH && P.t[i].engine == EN_ZONES)
#define RADIO(i) (P.t[i].type == TY_SYNTH && P.t[i].engine == EN_BADREC)       /* a BAD RECEPTION's kept sounds: the first eight places, one a station (docs/M0-AUDIT.md 808) */
#define SOUNDS(i) (ELASTI(i) || RADIO(i) || (P.t[i].type == TY_SYNTH && P.t[i].engine == EN_WAVES))     /* .. and a WAVES makes them tables (docs/DEVICES-PLAN.md 5.3): a synth that holds sixteen sounds */
#define SPLACE(i, a) ((a) & (RADIO(i) ? RX_NS - 1 : 15))        /* .. and which of its places a command means */
static void rl_hold(int t, uint32_t inst, int param, float base)
{
    int i, free_at = -1;
    for (i = 0; i < NRL; i++) {
        if (g_rl[i].on && g_rl[i].t == t && g_rl[i].inst == inst && g_rl[i].param == param)
            return;
        if (!g_rl[i].on && free_at < 0)
            free_at = i;
    }
    if (free_at >= 0)
        g_rl[free_at].on = 1, g_rl[free_at].t = (int8_t)t, g_rl[free_at].inst = inst, g_rl[free_at].param = (int16_t)param, g_rl[free_at].base = base;
}
static void rl_end(void);

/* Room for one more device (docs/M0-AUDIT.md 32)? add: what it would cost past what it takes the place of, in tenths
 * of a percent of a block on the Move. Always yes on a host that set no budget */
static int room(int add)
{
    const fd_res *q = rm_peek();
    return q->budget <= 0 || add <= 0 || rm_cost(&P) + add <= q->budget;
}
static const char *const NO_ROOM = "More than the Move can play at once: take a device out first";
static int cls(const fd_devtype *y) { return y ? rm_class_cost(y->cost, 0) : 0; }

/* The place on kit track t that a pad command means by a (docs/M0-AUDIT.md 82): a pad's own, 0 to FD_NPAD - 1; a
 * further layer's, as the project names it, which must be some pad's; or FD_NSLOT more than a pad: one more layer on
 * that pad, made here and now the one shown. -1, and why: there is no such place, or no room for the layer */
static int kit_place(int t, int a, const char **why)
{
    fd_track *tr = &P.t[t];
    *why = "No such pad";
    if (a >= 0 && a < FD_NPAD)
        return a;
    if (a >= FD_NPAD && a < FD_NSLOT) {
        *why = "That layer is no longer there";
        return m_slot_pad(tr, a) >= 0 ? a : -1;
    }
    if (a >= FD_NSLOT && a < FD_NSLOT + FD_NPAD) {
        const int pad = a - FD_NSLOT, s = m_lay_add(tr, pad);
        *why = s == -1 ? "A pad holds eight layers, which is all it holds" : "This kit has no room for another layer";
        if (s >= 0 && pad == (tr->pad_sel & (FD_NPAD - 1)))
            tr->lay_sel = (uint8_t)(m_lay_n(tr, pad) - 1);
        return s < 0 ? -1 : s;
    }
    return -1;
}
static int refuse_code(fd_reply *r, int code, const char *why)     /* a refusal of a kind a program tells apart: core/cmd.h FD_E_* (docs/M0-AUDIT.md 488) */
{
    r->result = -1, r->code = code;
    snprintf(r->err, sizeof r->err, "%s", why);
    return 0;
}
static int refuse(fd_reply *r, const char *why) { return refuse_code(r, FD_E_REFUSED, why); }
static void launch_at(int t, int c, int when);
static int clip_into(const fd_clip *src, int from, int t, int c, const fd_lkind *kl, const fd_lkind *km);
static int au_kind(int from, int to);
static int au_ready(const fd_cmd *k, const void *blob, int nblob, fd_reply *r);
static void au_bring(void);
static void au_land(fd_clip *cl, int from, int to);
static void rec_end_on(const fd_cmd *k);
/* the helpers above, for the command layer's other files (cmd_int.h: cmd_clip.c) */
fd_clip *cx_clip(int t, int c) { return SXCL(t, c); }
int cx_refuse(fd_reply *r, const char *why) { return refuse(r, why); }
int cx_refuse_code(fd_reply *r, int code, const char *why) { return refuse_code(r, code, why); }
const char *cx_name(void) { return g_name; }
void cx_kept(int t, int c) { g_markh[t][c] = clip_hash(&P.t[t].clip[c]); }
void cx_sx_keep(const char *what, int s, int ci) { sx_keep(what, s, ci); }
void cx_mark(int t, int c) { mark(t, c); }
void cx_touch_clip(int t, int c) { touch_clip(t, c); }
void cx_touch_track(int t) { touch_track(t); }
void cx_touch_arr(int t) { touch_arr(t); }
void cx_touch_project(void) { touch_project(); }
int cx_clip_into(const fd_clip *src, int from, int t, int c, const fd_lkind *kl, const fd_lkind *km) { return clip_into(src, from, t, c, kl, km); }
int cx_au_kind(int from, int to) { return au_kind(from, to); }
int cx_au_ready(const fd_cmd *k, const void *blob, int nblob, fd_reply *r) { return au_ready(k, blob, nblob, r); }
void cx_au_bring(void) { au_bring(); }
void cx_launch_at(int t, int c, int when) { launch_at(t, c, when); }
void cx_rec_end_on(const fd_cmd *k) { rec_end_on(k); }
static int clip_blank(const fd_clip *cl);
int cx_clip_blank(const fd_clip *cl) { return clip_blank(cl); }

/* a name from a blob: as much as fits, ended */
static void name_from(char *out, size_t cap, const void *blob, int n)
{
    const size_t len = !blob || n <= 0 ? 0 : (size_t)n < cap - 1 ? (size_t)n : cap - 1;
    if (len)
        memcpy(out, blob, len);
    out[len] = 0;
}

/* clip src, of track from (a track, or FD_NT + s a strip), into slot c of track t, which it replaces: each lock onto the same kind of device
 * there, or dropped (261), its lanes' play modes with them. How many locks were dropped. The caller keeps the slot for undo first (CLIP_COPY,
 * CLIP_PUT, CLIP_MOVE: docs/M0-AUDIT.md 366, 367) */
/* kl, km: the held clip's locks and lane modes by their devices as they were when held (CLIP_PUT: 389), or 0: by the source as it is (a copy, a move) */
static int clip_into(const fd_clip *src, int from, int t, int c, const fd_lkind *kl, const fd_lkind *km)
{
    fd_clip *cl = SXCL(t, c);
    int i, n2 = 0, dropped = 0;
    touch_clip(t, c);
    *cl = *src;
    cl->used = 1;
    if (from == t && !kl)
        return 0;
    au_land(cl, from, t);
    for (i = 0; i < cl->nl; i++) {
        uint32_t in;
        int pa;
        if (kl ? r_lock_place(&P, from, t, &kl[i], cl->l[i].inst, cl->l[i].param, &in, &pa) : r_lock_carry(&P, from, t, cl->l[i].inst, cl->l[i].param, &in, &pa)) {
            int j;
            for (j = 0; j < n2 && !(cl->l[j].step == cl->l[i].step && cl->l[j].inst == in && cl->l[j].param == (uint8_t)pa); j++)
                ;
            if (j < n2)                                 /* (never two locks of one step, device and value: the second is not pasted, and is counted, 397) */
                continue;
            cl->l[n2] = cl->l[i];
            cl->l[n2].inst = in, cl->l[n2].param = (uint8_t)pa;
            n2++;
        }
    }
    dropped = cl->nl - n2;
    cl->nl = (uint16_t)n2;
    for (i = n2 = 0; i < cl->nlm && i < FD_NLM; i++) {     /* (its lanes' play modes by the same rule; one whose device is not there goes: BETA-18-REVIEW B9, 296) */
        uint32_t in;
        int pa;
        if (km ? r_lock_place(&P, from, t, &km[i], cl->lm[i].inst, cl->lm[i].param, &in, &pa) : r_lock_carry(&P, from, t, cl->lm[i].inst, cl->lm[i].param, &in, &pa)) {
            int j;
            for (j = 0; j < n2 && !(cl->lm[j].inst == in && cl->lm[j].param == (uint8_t)pa); j++)
                ;
            if (j < n2)                                 /* (one lane mode a device's value, as above) */
                continue;
            cl->lm[n2] = cl->lm[i];
            cl->lm[n2].inst = in, cl->lm[n2].param = (uint8_t)pa;
            n2++;
        }
    }
    for (i = n2; i < cl->nlm && i < FD_NLM; i++)
        memset(&cl->lm[i], 0, sizeof cl->lm[0]);
    cl->nlm = (uint8_t)n2;
    return dropped;
}
/* a clip from track `from` onto `to` would cross between sound and notes: an audio track's clips are sound, the others' notes (393). From one audio track
 * to another it goes, its sound with it (au_ready, below: 604). The words have no colon: the Move speaks them */
const char *const FD_AU_KIND = "Audio clips go on audio tracks, note clips on the others";
const char *const FD_AU_FROM = "The track that sound was on is no longer an audio track";
static int au_kind(int from, int to)
{
    return from != to && from >= 0 && from < FD_NT && to >= 0 && to < FD_NT && (P.t[from].type == TY_AUDIO) != (P.t[to].type == TY_AUDIO);
}
/* While a clip is being recorded into by REC_CLIP (waiting to begin, or begun) it changes only by what the recording writes: the notes played and the
 * knobs turned recorded as locks. Every other command addressed to that clip that would change its content or its shape is refused before anything
 * changes, the recording going on (BETA-18-REVIEW-6, the design session's rule, docs/M0-AUDIT.md 461). One that would change nothing is taken. Its
 * words have no colon: the Move speaks them */
static const char *const REC_BUSY = "That clip is being recorded. Edit it when the recording ends";     /* (within a reply's 63 characters: 473) */
int fd_cmd_rec_busy(const fd_reply *r) { return r && r->result == -1 && r->code == FD_E_REC_BUSY; }     /* (by its code, never its words: 488) */
/* CLIP_SPAN's and CLIP_LEN's change of a clip's shape: the commands' own code, and the judgement of 461 on a copy (the same casts, 467) */
static void len_by_hand(fd_clip *cl, int was);
void span_do(fd_clip *cl, const fd_cmd *k)
{
    const int was = cl->len;
    int top;
    if (k->a >= 0) {                                    /* another first page: the loop from its first step; the same page keeps its step (531) */
        const uint16_t la = (uint16_t)(k->a >= FD_NPAGE ? FD_NPAGE - 1 : k->a);
        if (la != cl->la)
            cl->la = la, cl->lo = 0;
    }
    top = FD_NS - m_clip_start(cl);
    if (k->b >= 0)
        cl->len = (uint16_t)(k->b < 1 ? 1 : k->b);
    if (cl->len > top)
        cl->len = (uint16_t)top;
    if (k->d >= 0)
        cl->pages = (uint16_t)(k->d < 1 ? 1 : k->d > FD_NPAGE ? FD_NPAGE : k->d);
    cl->used = 1;
    len_by_hand(cl, was);
    m_clip_bound(cl);                                   /* (the one guard: 395) */
}
/* CLIP_LOOP's: the loop from step a, b steps long, within step 256; the pages grow to its end (531) */
void loop_do(fd_clip *cl, const fd_cmd *k)
{
    const int was = cl->len;
    const int a = k->a < 0 ? 0 : k->a >= FD_NS ? FD_NS - 1 : k->a;
    cl->la = (uint16_t)(a / 16), cl->lo = (uint8_t)(cl->au ? 0 : a % 16);
    cl->len = (uint16_t)(k->b < 1 ? 1 : k->b > FD_NS - m_clip_start(cl) ? FD_NS - m_clip_start(cl) : k->b);
    cl->used = 1;
    len_by_hand(cl, was);
    m_clip_bound(cl);
}
/* An audio clip was `was` steps long and is given a length by hand: its sound fills that length, so the silence past the sound's end goes (ae over 1:
 * AUDIO_LAY, 565); twice or half as long keeps it, as twice or half the speed (571) */
static void len_by_hand(fd_clip *cl, int was)
{
    if (cl->au && cl->ae > 1 && cl->len != was && cl->len != 2 * was && 2 * cl->len != was)
        cl->ae = 1;
}
void len_do(fd_clip *cl, const fd_cmd *k)
{
    const int was = cl->len;
    cl->len = (uint16_t)(k->a < 1 ? 1 : k->a > FD_NS ? FD_NS : k->a);
    cl->used = 1;
    len_by_hand(cl, was);
    m_clip_bound(cl);                                   /* (within its loop's room: a loop from page 9 holds 128 steps, 455) */
}
/* the commands of class RC_CLIP and RC_SHAPE (cmd.def), before anything: 1 refused; 2 it would change nothing, so it does nothing, an OK reply and no
 * step kept (467); 0 neither. The rule is rec_rule's (497) */
static int rec_busy(const fd_cmd *k)
{
    const int rc = fd_cmd_rec_class(k->op);
    return rc == RC_CLIP || rc == RC_SHAPE ? rec_rule(k) : RR_ALLOW;
}
/* a slot holding nothing a person made: as a new project's empty slot is, its used mark aside (REC_CLIP records only into one: 384) */
static int clip_blank(const fd_clip *cl)
{
    static fd_clip z;
    static int ready;
    uint8_t u;
    if (!ready)
        m_clip_init(&z), ready = 1;
    u = z.used, z.used = cl->used;
    {
        const int same = !memcmp(&z, cl, sizeof z);
        z.used = u;
        return same;
    }
}
int fd_clip_blank(const fd_clip *cl) { return clip_blank(cl); }     /* (the Move sends REC_CLIP only where this would take it: beta 19's answer 10, 535) */
void rows_forget(void);
static uint32_t g_unpress[FD_NT];                       /* a track whose mapping of PRESSURE a hand took away, by its instrument's id: no pressure makes one there (press_map, 809). Not kept: another instrument
                                                           is another id, and another project forgets them */
static void halt(void)
{
    int t;
    q_play(0);
    q_rec_forget();                                     /* every recording forgotten, whatever the clock was doing: a count-in too (384) */
    for (t = 0; t < FD_NT; t++)
        d_all_off(t);
    Q.apos = 0, Q.rec = 0, Q.arec = 0;
    q_touch_end(), memset(g_sxr, 0, sizeof g_sxr);      /* (nor what the hand held for that one's lanes: 599) */
    memset(g_rl, 0, sizeof g_rl);                       /* (values held for a knob being recorded were the other project's) */
    rc_drop();                                          /* a recording under way is not this project's any more */
    clip_held_forget(), g_ahold.n = g_ahold.nc = 0;                                 /* (a clip held is the other project's: forgotten, docs/M0-AUDIT.md 366) */
    rows_forget();                                      /* (and a copied scene: the owner's answer 8, 500) */
    memset(g_unpress, 0, sizeof g_unpress);
}

static int apply(const fd_cmd *k, const void *blob, int nblob, fd_reply *r);
/* a macro lets a value go (docs/M0-AUDIT.md 80): it is back at its MIN, and the hand's to turn again */
static void m_mac_let(int t, int at)                    /* a macro's mapping let go: the value back at its MIN (t: a track, or FD_NT + s a strip) */
{
    const fd_map *m = &m_mm(&P, t)->map[at];
    fd_inst in;
    if (r_find(&P, t, m->inst, &in) && m->param < in.np) {
        const float v = m_par_stored(dev_param(in.ty->dev, m->param), m->a);
        if (in.p) in.p[m->param] = v;
        else if (in.role == RL_SMIX) dev_set(0, DV_SMIX0 + in.at, m->param, v);
    }
}
static fd_prep *g_prep;                                 /* what was made ready for the command being applied */

/* A recording waits to be put away: the host gives the settle (AUDIO_REC, a 3) from a thread that may take the time */
int fd_rec_waiting(void) { return rc_get()->state == RC_DONE; }
/* for where one thread does everything: the settle, if one is due. 1: it was given */
int fd_bake_waiting(void) { return d_bake(0, 0, 0, 0, 0) == 2; }
int fd_rec_settle(void)
{
    fd_cmd k;
    if (fd_bake_waiting()) {
        memset(&k, 0, sizeof k);
        k.op = FC_PAD_BAKE, k.flags = FD_CF_CONT, k.c = -1, k.dv = -1, k.pad = -1, k.b = 2;
        d_bake(0, 0, 0, 0, 0);
        {
            int bt, bp;
            d_bake(&bt, &bp, 0, 0, 0);
            k.t = (int16_t)bt, k.a = bp;
        }
        fd_cmd_apply(&k, 0, 0, 0);
        return 1;
    }
    if (!fd_rec_waiting())
        return 0;
    memset(&k, 0, sizeof k);
    k.op = FC_AUDIO_REC, k.flags = FD_CF_CONT, k.t = (int16_t)rc_get()->t, k.c = (int16_t)rc_get()->c, k.dv = -1, k.pad = -1, k.a = 3;
    fd_cmd_apply(&k, 0, 0, 0);
    return 1;
}
/* The land: what was recorded becomes the clip's sound, where it lies, and the clip is made as long as it. A
 * recording that ran from bar to bar is exactly its bars. One that ended where it was told is the nearest whole
 * number of steps: ended early, the rest of its last step is silence; ended late, what lies past the last step is
 * still in the sound, past where the clip plays. The clip begins the input's lateness into the sound. Returns its
 * steps, or 0 */
/* BARS 17-24, as the page names a stretch; 101-104 where the word has no room in a clip's eleven letters */
void fd_bars_name(int a, int e, char *out, int cap)
{
    char x[16], y[16], b[40];
    snprintf(x, sizeof x, a % 16 == 0 ? "%d" : "%d.%d", a / 16 + 1, a % 16 + 1);
    snprintf(y, sizeof y, (e + 1) % 16 == 0 ? "%d" : "%d.%d", e / 16 + 1, e % 16 + 1);
    if (!strcmp(x, y)) snprintf(b, sizeof b, "BAR %s", x);
    else snprintf(b, sizeof b, "BARS %s-%s", x, y);
    snprintf(out, (size_t)cap, "%s", strlen(b) > 11 ? strchr(b, ' ') + 1 : b);
}
static int rec_land_tl(void);
static int rec_land(void)
{
    const fd_rec *q = rc_get();
    const int t = q->t, c = q->c, lat = q->lat;
    const double spf = FD_SR * 60.0 / ((double)P.bpm * 4.0);
    fd_clip *cl = &P.t[t].clip[c < 0 ? 0 : c];
    int steps, body, n;
    if (P.t[t].type == TY_KIT && q->n >= 64 && q->slot >= 0 && q->slot < FD_NPAD) {
        /* A kit's pad (docs/M0-AUDIT.md 98): what was recorded is the pad's sound, where it lies, all of it. The pad
         * keeps the name it had; an empty one takes the recording's. No clip is touched and nothing is launched */
        char nm[24];
        const int had = P.t[t].slot[q->slot].src == SRC_SAMPLE && d_sample_frames(t, q->slot) > 1;
        snprintf(nm, sizeof nm, "%s", had ? d_sample_name(t, q->slot) : q->name);
        touch_track(t);
        m_pad_sample(&P.t[t].slot[q->slot]);
        d_sample_lend(t, q->slot, q->buf, q->n, nm);
        rc_landed(q->n);
        return 1;
    }
    if (c < 0)
        return rec_land_tl();
    if (P.t[t].type != TY_AUDIO || q->n < 64) {         /* the track is something else by now, or next to nothing was recorded */
        rc_landed(0);
        return 0;
    }
    if (q->end >= 0) {
        steps = (int)((q->end - q->start) / FD_STEP), body = q->n;
        steps = steps < 16 ? 16 : steps > FD_NS ? FD_NS : steps;
    } else {
        steps = (int)floor((double)q->n / spf + 0.5);
        steps = steps < 1 ? 1 : steps > FD_NS ? FD_NS : steps;
        body = (int)ceil((double)steps * spf);
    }
    if (lat + body > q->cap)
        body = q->cap - lat;
    n = lat + (body > q->n ? body : q->n);
    n = n > q->cap ? q->cap : n;
    {
        const char *const was = g_name;                 /* (the Move's screen names what an undo undid) */
        g_name = "RECORDING";
        mark(t, c);
        g_name = was;
    }
    touch_clip(t, c), touch_track(t);
    m_pad_sample(&P.t[t].slot[q->slot]);
    d_sample_lend(t, q->slot, q->buf, n, q->name);
    m_au_fresh(cl);
    cl->au = (uint8_t)(q->slot + 1), cl->as = (float)((double)lat / n), cl->ae = (float)((double)(lat + body) / n);
    cl->ae = cl->ae > 1 ? 1 : cl->ae;
    cl->len = (uint16_t)steps, cl->speed = 5, cl->used = 1;
    m_clip_bound(cl);                                   /* (a loop moved on the slot before: within its room, 455) */
    if (P.t[t].clip_sel != c)
        P.t[t].clip_sel = (uint8_t)c;
    if (Q.playing) {
        if (q->end >= 0)                                /* from the very bar it ended on: the stretch being made holds it */
            Q.tr[t].queued = (int8_t)c, Q.tr[t].qtick = q->end;
        else
            q_launch(t, c, 0);
    }
    rc_landed(n);
    return steps;
}

/* The land onto a timeline (docs/M0-AUDIT.md 593): clips of the timeline's own, sixteen bars at the most in each, laid where it was recorded; what was there gives
 * way. A recording that ran from bar to bar is exactly its bars; one ended where it was told, the nearest whole number of sixteenths. One step of undo */
static int rec_land_tl(void)
{
    const fd_rec *q = rc_get();
    const int t = q->t, lat = q->lat;
    const double spf = FD_SR * 60.0 / ((double)P.bpm * 4.0);
    fd_tline *const tl = m_tl(&P, t);
    fd_clip *const cls = P.t[t].clip;
    int steps, n, from, body;
    if (P.t[t].type != TY_AUDIO || q->n < 64 || m_own_slot(tl, cls) < 0 || tl->na >= FD_NARR || (q->rn && q->end < 0)) {      /* (a render that did not come to the loop's end is none) */
        rc_landed(0);
        return 0;
    }
    steps = q->end >= 0 ? (int)((q->end - q->start) / FD_STEP) : (int)floor((double)q->n / spf + 0.5);
    steps = steps < 1 ? 1 : steps;
    body = q->end >= 0 ? q->n : (int)ceil((double)steps * spf);
    if (lat + body > q->cap)
        body = q->cap - lat;
    n = lat + (body > q->n ? body : q->n);
    n = n > q->cap ? q->cap : n;
    u_push_arr(q->rn ? "RENDER" : "RECORDING", t);
    if (q->rn) {                                        /* a render (805): one step with the track made for it; it is heard: its track plays its timeline */
        char on[24];
        if (q->rn == 2)
            u_join_type(t, "RENDER");
        snprintf(on, sizeof on, "%d %.11s", t + 1, P.t[t].name);
        u_note(on, -1, 0, 0);
        if (!(P.afol >> t & 1))
            q_arr_follow(t, 1), touch_project();
    }
    {   /* an item it lies within keeps both its sides: what comes after is an item of its own, as a split makes it */
        const int i = m_arr_at(tl, q->at), end = q->at + steps;
        if (i >= 0 && (int)tl->arr[i].at < q->at && (int)tl->arr[i].at + tl->arr[i].len > end && tl->na < FD_NARR) {
            const fd_arr a = tl->arr[i];
            const int cl = a.clip >= FD_NC ? m_own_copy(tl, cls, a.clip) : a.clip;
            if (cl >= 0) {
                tl->arr[i].len = (uint16_t)(q->at - (int)a.at);
                m_arr_lay(tl, end, (int)a.at + a.len - end, cl, a.off + end - (int)a.at);
                touch_clip(t, cl);
            }
        }
    }
    touch_track(t);
    m_pad_sample(&P.t[t].slot[q->slot]);
    d_sample_lend(t, q->slot, q->buf, n, q->name);
    for (from = 0; from < steps; from += FD_NS) {
        const int cl = m_own_slot(tl, cls), len = steps - from > FD_NS ? FD_NS : steps - from;
        if (cl < 0 || tl->na >= FD_NARR)
            break;
        u_own_keep(t, cl);
        m_clip_init(&cls[cl]);
        snprintf(cls[cl].name, sizeof cls[cl].name, "%.11s", q->name);
        cls[cl].src = 255, cls[cl].used = 1;
        m_au_fresh(&cls[cl]);
        cls[cl].au = (uint8_t)(q->slot + 1);
        cls[cl].as = (float)(((double)lat + from * spf) / n), cls[cl].ae = (float)(((double)lat + (from + len) * spf) / n);
        if (cls[cl].ae > 1 && cls[cl].ae < 1.0001f)
            cls[cl].ae = 1;
        if (!(cls[cl].as < 0.9999f))
            break;
        cls[cl].len = (uint16_t)len, cls[cl].speed = 5;
        m_clip_bound(&cls[cl]);
        touch_clip(t, cl);
        m_arr_lay(tl, q->at + from, len, cl, 0);
    }
    touch_arr(t);
    rc_landed(n);
    return steps;
}

static void launch_at(int t, int c, int when)
{
    if (c >= 0 && SXT(t)) {                             /* a strip's clip: its chosen one, as a track's (274) */
        if (P.ssel[t - FD_NT] != c || !SXCL(t, c)->used)
            P.ssel[t - FD_NT] = (uint8_t)c, SXCL(t, c)->used = 1, touch_project();
    } else if (c >= 0 && (P.t[t].clip_sel != c || !P.t[t].clip[c].used)) {
        P.t[t].clip_sel = (uint8_t)c;
        P.t[t].clip[c].used = 1;
        touch_track(t), touch_clip(t, c);
    }
    q_launch_at(t, c, Q.playing ? when : LAT_ONCE);
    if (c >= 0 && !Q.playing)
        q_play(1);
}

/* ------------------------------------------------------------------ a pad kept for undo (docs/M0-AUDIT.md 85)
 * A step of undo that is a kit's pad: everything the pad holds, its layers with their devices, values and ids, its
 * routing, and the sounds themselves, taken out of the sampler and held here rather than let go. Undo puts them back
 * and keeps what the pad held instead, for redo. A few are kept at once; one more than that lets the oldest go. */
typedef struct { uint8_t used, t, pad, n, mute, solo, lone; fd_slot slot[FD_NLAY]; fd_samp smp[FD_NLAY]; } padsnap;      /* lone: no later sound goes on in it (grab_keep) */
#define NPSN 20
#define NPSS 4                                          /* .. and of those that hold sounds of their own, which are large (a place that held none costs nothing to keep: 604) */
static padsnap PSN[NPSN];
/* a place for one more, the oldest let go until there is one; sound: it will hold a sound of its own. -1: none (never, while the journal and this agree) */
static int psn_free(int sound)
{
    for (;;) {
        int i, j, at = -1, held = 0;
        for (i = 0; i < NPSN; i++) {
            int own = 0;
            if (!PSN[i].used) {
                at = at < 0 ? i : at;
                continue;
            }
            for (j = 0; j < PSN[i].n && j < FD_NLAY; j++)
                own |= PSN[i].smp[j].own && PSN[i].smp[j].d;
            held += own;
        }
        if (at >= 0 && (!sound || held < NPSS))
            return at;
        if (u_pad_oldest() < 0)
            return -1;
    }
}
/* the pad's all, out of the project: it is left holding nothing, with no further layers */
static void pad_take(int t, int pad, padsnap *o)
{
    fd_track *tr = &P.t[t];
    int i;
    memset(o, 0, sizeof *o);
    o->used = 1, o->t = (uint8_t)t, o->pad = (uint8_t)pad, o->n = (uint8_t)m_lay_n(tr, pad);
    o->mute = (tr->pmute >> pad) & 1u, o->solo = (tr->psolo >> pad) & 1u;      /* its mute and its solo are of what it holds */
    tr->pmute &= ~(1u << pad), tr->psolo &= ~(1u << pad);
    for (i = 0; i < o->n; i++) {
        const int s = m_lay_slot(tr, pad, i);
        o->slot[i] = tr->slot[s];
        d_sample_out(t, s, &o->smp[i]);
    }
    while (m_lay_n(tr, pad) > 1)
        m_lay_del(tr, pad, m_lay_n(tr, pad) - 1);
    m_pad_clear(&tr->slot[pad]);
}
/* .. and back into it: the pad must hold nothing. A layer the kit has no place for any more is let go */
static void pad_put(padsnap *o)
{
    fd_track *tr = &P.t[o->t];
    int i;
    for (i = 0; i < o->n; i++) {
        const int s = i == 0 ? o->pad : m_lay_add(tr, o->pad);
        if (s < 0) {
            d_samp_free(&o->smp[i]);
            continue;
        }
        tr->slot[s] = o->slot[i];
        tr->slot[s].of = (uint8_t)(i ? o->pad + 1 : 0);
        d_sample_in(o->t, s, &o->smp[i]);
        memset(&o->smp[i], 0, sizeof o->smp[i]);
    }
    tr->pmute = (tr->pmute & ~(1u << o->pad)) | (uint32_t)o->mute << o->pad, tr->psolo = (tr->psolo & ~(1u << o->pad)) | (uint32_t)o->solo << o->pad;
    m_lay_fix(tr);
}
/* two pads of a kit change places: what each holds, with its further layers, its sound, its mute and its solo. Done
 * again it is undone, and so it is its own step of undo (docs/M0-AUDIT.md 87) */
void u_pads_swap(int t, int a, int b)
{
    fd_track *tr = &P.t[t];
    const fd_slot x = tr->slot[a];
    uint8_t ll[FD_NLAY - 1];
    if (tr->type != TY_KIT || a == b)
        return;
    q_hush(t);
    tr->slot[a] = tr->slot[b], tr->slot[b] = x;
    d_sample_swap(t, a, b);
    memcpy(ll, tr->lay[a], sizeof ll), memcpy(tr->lay[a], tr->lay[b], sizeof ll), memcpy(tr->lay[b], ll, sizeof ll);       /* each pad's further layers go with what it holds: they stay in their places, and are the other pad's now */
    m_lay_fix(tr);
    {                                                   /* its mute and its solo go with what the pad holds */
        const uint32_t ma = (tr->pmute >> a) & 1u, mb = (tr->pmute >> b) & 1u, sa = (tr->psolo >> a) & 1u, sb = (tr->psolo >> b) & 1u;
        tr->pmute = (tr->pmute & ~(1u << a | 1u << b)) | mb << a | ma << b;
        tr->psolo = (tr->psolo & ~(1u << a | 1u << b)) | sb << a | sa << b;
    }
}
void u_pad_drop(int ps)
{
    int i;
    if (ps < 0 || ps >= NPSN || !PSN[ps].used)
        return;
    if (PSN[ps].used == 2)
        PSN[ps].n = 1;
    for (i = 0; i < PSN[ps].n; i++)
        d_samp_free(&PSN[ps].smp[i]);
    PSN[ps].used = 0;
}
void u_pad_swap(int ps)
{
    padsnap now;
    if (ps >= 0 && ps < NPSN && PSN[ps].used == 2) {    /* one place's sound and values (a sound trimmed or made louder): they change with what the place has now */
        padsnap *o = &PSN[ps];
        fd_track *tr = &P.t[o->t];
        fd_slot was = tr->slot[o->pad];
        fd_samp ws;
        const int el = tr->type == TY_SYNTH && tr->engine == EN_ELASTI, radio = tr->type == TY_SYNTH && tr->engine == EN_BADREC;
        if (tr->type == TY_SYNTH && !el && !radio)      /* (an audio track's places too: docs/M0-AUDIT.md 132) */
            return;
        if (radio && o->pad < RX_NS)                    /* a radio's: how long it plays of it, or that it plays its track */
            was.p[SM_START] = (float)tr->sblob[RXB_KEPT + o->pad], tr->sblob[RXB_KEPT + o->pad] = (int16_t)lroundf(o->slot[0].p[SM_START]);
        if (el)                                         /* an ELASTICAT's range goes with its sound: kept where a sampler keeps its start and end */
            was.p[SM_START] = tr->synth[EL_RSTART], was.p[SM_END] = tr->synth[EL_REND];
        q_hush(o->t);
        if (tr->type == TY_AUDIO)                       /* (a copy that means this sound keeps which it was: 640) */
            held_out(o->t, o->pad);
        d_sample_out(o->t, o->pad, &ws);
        tr->slot[o->pad] = o->slot[0];
        if (el)
            tr->synth[EL_RSTART] = o->slot[0].p[SM_START], tr->synth[EL_REND] = o->slot[0].p[SM_END];
        d_sample_in(o->t, o->pad, &o->smp[0]);
        if (tr->type == TY_AUDIO)
            held_in(o->t, o->pad);
        o->slot[0] = was, o->smp[0] = ws;
        return;
    }
    if (ps < 0 || ps >= NPSN || !PSN[ps].used || P.t[PSN[ps].t].type != TY_KIT)
        return;
    q_hush(PSN[ps].t);
    pad_take(PSN[ps].t, PSN[ps].pad, &now);
    pad_put(&PSN[ps]);
    PSN[ps] = now;
}
/* A track as it was before it became another kind (docs/M0-AUDIT.md 89): the whole of it, and the sounds of the places
 * the change gives other sounds (bit i of mask: place i). A few are kept (docs/M0-AUDIT.md 93), each a step of undo */
#define NTSN 4
static struct { int used, t, places; uint64_t mask, miss; fd_track trk; fd_samp smp[FD_NSLOT]; } TSNS[NTSN];     /* places: of the track only the places in mask are kept, with their sounds (chain_keep, 808); miss: the ones whose files were missing */
void u_type_drop(int ts)
{
    int i;
    if (ts < 0 || ts >= NTSN)
        return;
#define TSN TSNS[ts]
    for (i = 0; i < FD_NSLOT && TSN.used; i++)
        if (TSN.mask >> i & 1)
            d_samp_free(&TSN.smp[i]);
    TSN.used = 0, TSN.mask = 0, TSN.places = 0;
}
void u_type_swap(int ts)
{
    static fd_track tmp;
    int t, i;
    if (ts < 0 || ts >= NTSN || !TSN.used)
        return;
    t = TSN.t;
    if (!TSN.places) {
        q_hush(t);
        tmp = P.t[t], P.t[t] = TSN.trk, TSN.trk = tmp;
    }
    for (i = 0; i < FD_NSLOT; i++)
        if (TSN.mask >> i & 1) {
            const uint64_t bit = (uint64_t)1 << i, was = d_slot_missing(t, i) ? bit : 0;
            fd_samp now;
            if (TSN.places) {
                const fd_slot sl = P.t[t].slot[i];
                P.t[t].slot[i] = TSN.trk.slot[i], TSN.trk.slot[i] = sl;
            }
            d_sample_out(t, i, &now);
            d_sample_in(t, i, &TSN.smp[i]);
            d_sample_missing(t, i, (TSN.miss & bit) != 0);     /* (a place whose file is missing goes on saying so: 808) */
            TSN.smp[i] = now, TSN.miss = (TSN.miss & ~bit) | was;
        }
    if (!TSN.places)
        q_restart(t);
}
#undef TSN
/* A mapping read from a kit's, a chain's or a rack's text names its device by place (core.h, FD_MAP_PLACE): the id of
 * the device at that place on track tr now, or 0 */
static uint32_t place_id(const fd_track *tr, uint32_t inst)
{
    const int what = FD_MAP_WHAT(inst), at = (int)(inst & 255u), kit = tr->type == TY_KIT;
    if (!(inst & FD_MAP_PLACE))
        return 0;
    switch (what) {
    case 0: return !kit ? tr->id_src : at < FD_NPAD ? tr->slot[at].id : 0;
    case 1: return kit && at < FD_NPAD ? tr->slot[at].sid : 0;
    case 2: return at < FD_NINS ? tr->id_ins[at] : 0;
    case 3: return kit && at >= FD_NPAD && at < FD_NSLOT ? tr->slot[at].id : 0;
    case 4: return at < FD_NMFX ? tr->id_mfx[at] : 0;
    case 5: return at < FD_NMOD ? tr->id_mod[at] : 0;
    case 6: return tr->id_mix;
    }
    return 0;
}
/* A rack (docs/DEVICES-PLAN.md 1.3): its MIDI effects, modulators and macros in place of track t's. Their ids are new
 * (m_ids_fix, after); the notes the old MIDI effects held are ended first, and the modulators begin afresh */
static void rack_take(int t, const fd_track *rk)
{
    fd_track *tr = &P.t[t];
    static const int none[FD_NMOD] = { -1, -1, -1, -1, -1, -1, -1, -1 };
    z_hush(t);
    memcpy(tr->mfx, rk->mfx, sizeof tr->mfx), memcpy(tr->mfxp, rk->mfxp, sizeof tr->mfxp), tr->moff = rk->moff;
    memcpy(tr->mblob, rk->mblob, sizeof tr->mblob);     /* (each one's data: the arp's patterns, a chord of its own) */
    memset(tr->id_mfx, 0, sizeof tr->id_mfx);
    memcpy(tr->mod, rk->mod, sizeof tr->mod), memcpy(tr->modp, rk->modp, sizeof tr->modp), tr->modoff = rk->modoff;
    memset(tr->id_mod, 0, sizeof tr->id_mod);
    mods_slots(&tr->mm, none);
    tr->nmac = rk->nmac, memcpy(tr->mac, rk->mac, sizeof tr->mac), memcpy(tr->macname, rk->macname, sizeof tr->macname);
}
static int track_keep(const fd_cmd *k, int t, uint64_t mask);
/* An effects rack (docs/M0-AUDIT.md 281) onto track or strip t, the rack read into rk. Its effects take the place of t's, new
 * devices here, as one step of undo ("LOAD RACK"). On a track its macros and modulators are not loaded (the owner's rule): the
 * track keeps its own, and only their mappings onto the effects replaced go. On a return or the master its macros, modulators
 * and their mappings take the place of the strip's, as a rack's do on a track (rack_take). A lock on an effect replaced stays in
 * its clip and acts on nothing, as after a rack on a track; undo brings it all back. More effects than t has places: refused
 * before anything changes */
static int fx_rack_load(const fd_cmd *k, int t, const fd_track *rk, fd_reply *r)
{
    const int nfx = g_prep->fxr;
    int i, j, n = 0;
    if (nfx <= 0)
        return refuse(r, nfx < 0 ? "That effects rack holds no effect" : "That is not an effects rack");
    if (nfx > FD_NINS)
        return refuse(r, SXT(t) ? "That rack holds more effects than a return or the master has places for: nothing was changed"
                                : "That rack holds more effects than a track has places for: nothing was changed");
    if (SXT(t)) {
        static const int none[FD_NMOD] = { -1, -1, -1, -1, -1, -1, -1, -1 };
        const int s = t - FD_NT;
        fd_mm *mm = &P.sxm[s];
        u_push_strips("LOAD RACK", s);
        m_sx_from_track(&P, s, rk);
        mods_slots(mm, none);
        m_ids_fix(&P);
        for (i = 0; i < rk->nmap && mm->nmap < FD_NMAP; i++) {      /* its mappings, each finding the device where the rack said it sits: 2 an effect, 5 a modulator */
            const fd_map *m = &rk->map[i];
            const int what = FD_MAP_WHAT(m->inst), at = (int)(m->inst & 255u);
            const uint32_t id = !(m->inst & FD_MAP_PLACE) ? 0 : what == 2 ? m_sx_id(&P, s, at) : what == 5 && at < FD_NMOD ? mm->id_mod[at] : 0;
            if (id)
                mm->map[mm->nmap] = *m, mm->map[mm->nmap++].inst = id;
        }
        m_mac_apply(&P, t, -1);
        if (rm_park(&P))
            touch_all();
        touch_project();
        r->result = g_prep->kit_left;
        return 1;
    }
    {
        fd_track *tr = &P.t[t];
        uint32_t old[FD_NINS];
        const int k_ts = track_keep(k, t, 0);
        memcpy(old, tr->id_ins, sizeof old);
        for (i = 0; i < tr->nmap; i++) {               /* the track's own mappings onto the effects replaced go; the rest stay */
            int gone = 0;
            for (j = 0; j < FD_NINS; j++)
                gone |= old[j] && tr->map[i].inst == old[j];
            if (!gone)
                tr->map[n++] = tr->map[i];
        }
        tr->nmap = (uint8_t)n;
        memcpy(tr->ins, rk->ins, sizeof tr->ins), memcpy(tr->insp, rk->insp, sizeof tr->insp), memcpy(tr->iblob, rk->iblob, sizeof tr->iblob);
        memset(tr->id_ins, 0, sizeof tr->id_ins);       /* the rack's effects are new devices here */
        tr->off = (uint8_t)((tr->off & ~(15u * OFF_INS)) | (rk->off & 15u * OFF_INS));
        m_ids_fix(&P);
        m_mac_apply(&P, t, -1);
        x_insert_reset(t);
        u_push_type("LOAD RACK", t, k_ts);
        if (rm_park(&P))
            touch_all();
        touch_track(t);
        r->result = g_prep->kit_left;
        return 1;
    }
}
/* A place in TSNS for track t: the whole of it, or (places) only its places in mask; the sounds of those are taken out of the track */
static int ts_take(int t, uint64_t mask, int places)
{
    int ts, i;
    for (ts = 0; ts < NTSN && TSNS[ts].used; ts++)
        ;
    if (ts == NTSN) {
        u_type_oldest_gone();
        for (ts = 0; ts < NTSN - 1 && TSNS[ts].used; ts++)
            ;
        u_type_drop(ts);
    }
    TSNS[ts].used = 1, TSNS[ts].t = t, TSNS[ts].places = places, TSNS[ts].mask = TSNS[ts].miss = 0;
    if (places)
        memcpy(TSNS[ts].trk.slot, P.t[t].slot, sizeof P.t[t].slot);
    else
        TSNS[ts].trk = P.t[t];
    for (i = 0; i < FD_NSLOT; i++)
        if (mask >> i & 1) {
            TSNS[ts].miss |= (uint64_t)(d_slot_missing(t, i) != 0) << i;
            d_sample_out(t, i, &TSNS[ts].smp[i]);
            TSNS[ts].mask |= (uint64_t)1 << i;
        }
    return ts;
}
/* The track as it is, kept aside for a step of undo (u_push_type with what this returns), with the sounds of the places
 * in mask, which are taken out of it: the caller gives those places other sounds or none */
static int track_keep(const fd_cmd *k, int t, uint64_t mask)
{
    rec_end_on(k);                                      /* a recording on it ends first, cut: the track kept is as the recording left it (B2, 392) */
    q_hush(t);
    u_track_devices_gone(t);
    return ts_take(t, mask, 0);
}
/* The places whose sounds are lost, name and all, when synth track t gets the instrument `to` and only its values are kept (808): a radio's kept sounds, a WAVES' own.
 * 0: none are, or the new one is an ELASTICAT that goes on with a WAVES' sounds (named: it brings its own) */
static uint64_t own_sounds(int t, int to, int named)
{
    int i;
    if (P.t[t].type != TY_SYNTH || P.t[t].engine == to)
        return 0;
    for (i = 0; i < RX_NS && RADIO(t); i++)
        if (rx_kept_len(t, i))
            return (1u << RX_NS) - 1;
    for (i = 0; i < 16 && P.t[t].engine == EN_WAVES && (to != EN_ELASTI || named); i++)
        if (P.t[t].slot[i].path[0] && strcmp(P.t[t].slot[i].path, "builtin:16"))
            return 0xFFFFu;
    return 0;
}
static void places_none(int t, uint64_t mask)           /* .. they hold none, for the instrument that comes */
{
    int i;
    for (i = 0; i < FD_NSLOT; i++)
        if (mask >> i & 1)
            P.t[t].slot[i].path[0] = 0, d_sample_none(t, i);
}
/* A synth track's step of undo before it gets another instrument or a preset: its values, and those places as they are, what they say and what they hold (a grab may have
 * no file yet). Not the whole track: its clip plays on through the undo, and a mute or a take since then stays */
static void chain_keep(const char *what, int t, uint64_t own)
{
    u_push_chain(what, t);
    if (own)
        u_chain_sounds(ts_take(t, own, 1)), places_none(t, own);
}
/* the pad as it is becomes a step of undo, and is left holding nothing */
static void pad_keep(const char *what, int t, int pad)
{
    int ps, own = 0, l;
    for (l = 0; l < m_lay_n(&P.t[t], pad); l++)
        own |= d_sample_own(t, m_lay_slot(&P.t[t], pad, l));
    ps = psn_free(own);                                 /* (the oldest such step is given up where there is no room) */
    if (ps < 0) {                                       /* (never, while the journal and this agree) */
        padsnap gone;
        int i;
        pad_take(t, pad, &gone);
        for (i = 0; i < gone.n; i++)
            d_samp_free(&gone.smp[i]);
        return;
    }
    pad_take(t, pad, &PSN[ps]);
    u_push_pad(what, t, ps);
}
/* one place's sound and values become a step of undo; the place keeps its values and is left without its sound */
static int slot_keep(const char *what, int t, int slot)     /* -> the step's place in PSN; -1: none was made */
{
    const int ps = psn_free(d_sample_own(t, slot));
    if (ps < 0) {
        fd_samp gone;
        d_sample_out(t, slot, &gone), d_samp_free(&gone);
        return -1;
    }
    memset(&PSN[ps], 0, sizeof PSN[ps]);
    PSN[ps].used = 2, PSN[ps].t = (uint8_t)t, PSN[ps].pad = (uint8_t)slot, PSN[ps].n = 1;
    PSN[ps].slot[0] = P.t[t].slot[slot];
    d_sample_out(t, slot, &PSN[ps].smp[0]);
    u_push_pad(what, t, ps);
    return ps;
}
static void place_vals(int t, int slot)                 /* what goes with a place's sound and is kept elsewhere: into the place, for the step */
{
    fd_track *tr = &P.t[t];
    if (ELASTI(t))                                      /* an ELASTICAT's range goes with its sound (u_pad_swap) */
        tr->slot[slot].p[SM_START] = tr->synth[EL_RSTART], tr->slot[slot].p[SM_END] = tr->synth[EL_REND];
    if (RADIO(t))                                       /* .. and how long a radio's station plays of it */
        tr->slot[slot].p[SM_START] = (float)tr->sblob[RXB_KEPT + slot];
}
/* A sound, a drum synth or a starter sound about to go in place `slot` of track t (docs/M0-AUDIT.md 132): the place as
 * it is becomes a step of undo, on every kind of track that has places. Not for a sound put back (FD_CF_BACK), and not
 * again for the same place when the newest step is already that place's: a browser that loads each sound it rests on
 * makes one step, which gives back what the place held before the browsing began */
static void place_keep(const fd_cmd *k, const char *what, int t, int slot)
{
    if ((k->flags & FD_CF_BACK) || u_place_newest(t, slot))
        return;
    place_vals(t, slot);
    slot_keep(what, t, slot);
}
/* The last bars, or a scene, about to go in a place: always a step of its own, and one that no sound tried there afterwards goes on in. What was
 * just heard cannot be had again (808): one undo of the sound tried after it brings it back */
static void grab_keep(const char *what, int t, int slot)
{
    int ps;
    place_vals(t, slot);
    if ((ps = slot_keep(what, t, slot)) >= 0)
        PSN[ps].lone = 1;
}
/* A sound for station `slot` of the radio on track t: is there room beside the others it keeps? All of them together hold no more than an
 * instrument may (multi.h). 0: no, and r says by how much */
static int radio_room(int t, int slot, int frames, int ch, fd_reply *r)
{
    const int64_t sec = FD_SR * 8;                      /* (a second of two channels) */
    int64_t all = (int64_t)frames * ch * 4;
    int i;
    for (i = 0; i < RX_NS; i++)
        if (i != slot && rx_kept_len(t, i) && !rx_kept_gone(t, i))
            all += (int64_t)d_sample_frames(t, i) * d_sample_ch(t, i) * 4;
    if (all <= MU_PAGE_BYTES)
        return 1;
    {
        char w[sizeof r->err];
        snprintf(w, sizeof w, "The radio holds %d seconds of kept sound. This needs %d more", (int)(MU_PAGE_BYTES / sec), (int)((all - MU_PAGE_BYTES + sec - 1) / sec));
        return refuse(r, w);
    }
}
int u_place_newest(int t, int slot)
{
    const int ps = t >= 0 && t < FD_NT ? u_last_place(t) : -1;
    return ps >= 0 && ps < NPSN && PSN[ps].used == 2 && !PSN[ps].lone && PSN[ps].t == t && PSN[ps].pad == slot;
}
/* the place SAMPLE_EDIT means, or -1 */
static int edit_place(const fd_cmd *k)
{
    const char *why = "";
    if (k->t < 0 || k->t >= FD_NT)
        return -1;
    return P.t[k->t].type == TY_SAMPLER ? 0 : P.t[k->t].type == TY_KIT ? kit_place(k->t, k->a, &why) : SOUNDS(k->t) && !RADIO(k->t) ? k->a & 15 : -1;
}

/* the sound places of audio track t that are in use, a bit each: what a clip of it plays, what a clip held by a copy plays (390, 397) or a
 * copied scene's does (clip-fuzz's seed 1262, 604), and the place being recorded into */
static unsigned au_used(int t)
{
    const fd_rec *const q = rc_get();
    unsigned used = held_au(t);
    int c;
    for (c = 0; c < FD_NCA; c++)
        if (P.t[t].clip[c].au)
            used |= 1u << ((P.t[t].clip[c].au - 1) & 15);
    if (q->state != RC_IDLE && q->t == t)
        used |= 1u << (q->slot & 15);
    return used;
}
/* An audio clip's sound made anew (docs/M0-AUDIT.md 121). The place the clip reads, or -1; to: the place the new
 * sound goes, one no clip names, or -1 where every place is in use. The old sound is never touched, so other clips
 * that play it are left as they were and undo has only the clip to put back */
static int audio_edit(const fd_cmd *k, int *to)
{
    const fd_track *tr;
    int i;
    unsigned used;
    *to = -1;
    if (k->t < 0 || k->t >= FD_NT || k->c < 0 || k->c >= FD_NCA)
        return -1;
    tr = &P.t[k->t];
    if (tr->type != TY_AUDIO || !tr->clip[k->c].au)
        return -1;
    used = au_used(k->t);
    for (i = 0; i < 16 && (used >> i & 1); i++)
        ;
    *to = i < 16 ? i : -1;
    return tr->clip[k->c].au - 1;
}

/* ------------------------------------------------------------------ audio clips that go to another audio track (docs/M0-AUDIT.md 604)
 * A clip names one of its own track's sixteen sounds, so the sound goes with it: into a place of the other track that holds the very same sound already,
 * else one that holds nothing, else one no clip there plays. Which sounds a command needs is worked out from the command alone (au_needs), twice: by the
 * asker, who makes the copies (fd_cmd_prepare), and by the change itself, which finds their places before it writes anything (au_ready), then puts them
 * there (au_bring), each place's step of undo in the command's own group */
typedef struct { int8_t t, place, to; } au_need;
#define NBR 16
static int au_add(au_need *o, int n, int t, int au, int to)
{
    int i;
    if (n < 0 || !au || t == to || t < 0 || t >= FD_NT || to < 0 || to >= FD_NT || P.t[t].type != TY_AUDIO || P.t[to].type != TY_AUDIO)
        return n;
    for (i = 0; i < n; i++)
        if (o[i].t == t && o[i].place == au - 1 && o[i].to == to)
            return n;
    if (n == NBR)
        return -1;
    o[n].t = (int8_t)t, o[n].place = (int8_t)((au - 1) & 15), o[n].to = (int8_t)to;
    return n + 1;
}
static int held_need(au_need *o, int n, int i, int to)  /* .. the sound copy i means, wherever it is (640) */
{
    int t;
    const int p = held_src(i, &t);
    return p < 0 ? n : au_add(o, n, t, p + 1, to);
}
/* does a paste need a sound that is nowhere in the project any more? */
static int held_gone(const fd_cmd *k)
{
    int i, t, gone = 0;
    if (k->op == FC_CLIP_PUT)
        gone = held_src(0, &t) == -2;
    else if (k->op == FC_SCENE_OP && k->b == 1)
        for (i = 0; i < FD_NT; i++)
            gone |= held_src(HS_ROW + i, &t) == -2;
    else if (k->op == FC_ARR_GROUP && AG_PUT(k->a))
        for (i = 0; i < g_ahold.nc; i++)
            gone |= held_src(HS_GRP + i, &t) == -2;
    return gone;
}
/* how many, -1: more than sixteen */
static int au_needs(const fd_cmd *k, const uint8_t *b, int nb, au_need *o)
{
    const int t = k->t, trk = t >= 0 && t < FD_NT;
    int i, n = 0;
    switch (k->op) {
    case FC_CLIP_MOVE: case FC_CLIP_COPY:
        return trk && k->c >= 0 && k->c < FD_NCA ? au_add(o, 0, t, P.t[t].clip[k->c].au, k->a) : 0;
    case FC_CLIP_PUT:
        return trk ? held_need(o, 0, 0, t) : 0;
    case FC_SCENE_OP:                                   /* (a copied scene pasted: only a sound an undo took from its place is brought, 640) */
        for (i = 0; k->b == 1 && i < FD_NT; i++)
            n = held_need(o, n, HS_ROW + i, i);
        return n;
    case FC_ARR_LAY:
        return trk && k->pad >= 0 && k->pad < FD_NT && k->d >= 0 && k->d < FD_NCA ? au_add(o, 0, k->pad, P.t[k->pad].clip[k->d].au, t) : 0;
    case FC_ARR_EDIT:
        i = trk && k->b == 8 ? m_arr_at(m_tl(&P, t), k->a) : -1;
        return i >= 0 ? au_add(o, 0, t, P.t[t].clip[m_tl(&P, t)->arr[i].clip % FD_NCA].au, k->pad) : 0;
    case FC_ARR_GROUP:
        if (AG_PUT(k->a))
            for (i = 0; i < g_ahold.n; i++)
                n = g_ahold.g[i].h >= 0 ? held_need(o, n, HS_GRP + g_ahold.g[i].h, g_ahold.g[i].t + k->d) : n;
        for (i = 0; i < nb / 5 && b && (k->a == 0 || k->a == 1) && k->d; i++, b += 5) {
            const int at = b[0] < FD_NT ? m_arr_at(m_tl(&P, b[0]), (int)((uint32_t)b[1] | (uint32_t)b[2] << 8 | (uint32_t)b[3] << 16 | (uint32_t)b[4] << 24)) : -1;
            if (at >= 0)
                n = au_add(o, n, b[0], P.t[b[0]].clip[m_tl(&P, b[0])->arr[at].clip % FD_NCA].au, b[0] + k->d);
        }
        return n;
    default:
        return 0;
    }
}
/* track `to`'s place that holds the very same sound as place of track t, or -1 */
static int au_same(int t, int place, int to)
{
    const fd_slot *const a = &P.t[t].slot[place];
    const int n = d_sample_frames(t, place);
    const float *const x = d_sample_data(t, place);
    int i;
    for (i = 0; i < 16 && x && n > 0 && a->path[0]; i++) {
        const fd_slot *const b = &P.t[to].slot[i];
        const float *const y = d_sample_data(to, i);
        if (a->src == SRC_SAMPLE && b->src == SRC_SAMPLE && !strcmp(a->path, b->path) && y && d_sample_frames(to, i) == n && d_sample_rate(t, place) == d_sample_rate(to, i)
            && d_slot_missing(t, place) == d_slot_missing(to, i) && !fd_host_slot_waiting(to, i) && !fd_host_slot_waiting(t, place)
            && (x == y || !memcmp(x, y, sizeof(float) * (size_t)n)))
            return i;
    }
    return -1;
}
static void au_prepare(const fd_cmd *k, const void *blob, int nblob, fd_prep *p)
{
    au_need q[NBR];
    int i;
    const int n = au_needs(k, blob, nblob, q);
    for (i = 0; i < n; i++) {
        p->br[i].t = q[i].t, p->br[i].place = q[i].place, p->br[i].to = q[i].to;
        p->br[i].same = (int8_t)au_same(q[i].t, q[i].place, q[i].to);
        if (p->br[i].same < 0)
            p->br[i].pcm = d_sample_dup(q[i].t, q[i].place, &p->br[i].frames);
    }
    p->nbr = n > 0 ? n : 0;
}
static struct { au_need q; int8_t dest, put, from; } g_br[NBR];      /* the command's own: where each sound is, or goes; put: it is still to be put there; from: its copy in g_prep */
static int g_nbr;
static int au_ready(const fd_cmd *k, const void *blob, int nblob, fd_reply *r)
{
    au_need q[NBR];
    unsigned taken[FD_NT] = { 0 };
    const int n = au_needs(k, blob, nblob, q);
    int i, j, m, pass;
    g_nbr = 0;
    if (held_gone(k))
        return refuse(r, "The copied sound went with the undo. Redo, or copy again");
    if (n < 0)
        return refuse(r, "That is more than sixteen sounds at once. Move fewer clips");
    for (i = 0; i < n; i++) {
        const int t = q[i].t, place = q[i].place, to = q[i].to;
        unsigned used;
        g_br[i].q = q[i], g_br[i].dest = -1, g_br[i].put = 1, g_br[i].from = -1;
        for (m = 0; g_prep && m < g_prep->nbr; m++)
            if (g_prep->br[m].t == t && g_prep->br[m].place == place && g_prep->br[m].to == to)
                g_br[i].from = (int8_t)m;
        m = g_br[i].from;
        if (m >= 0 && (j = g_prep->br[m].same) >= 0 && d_sample_frames(to, j) == d_sample_frames(t, place) && !strcmp(P.t[t].slot[place].path, P.t[to].slot[j].path)) {
            g_br[i].dest = (int8_t)j, g_br[i].put = 0, taken[to] |= 1u << j;
            continue;
        }
        if (fd_rec_waiting() && d_sample_data(t, place) && d_sample_data(t, place) == rc_get()->buf)
            return refuse(r, "That recording is still being put away. Try again in a moment");
        if (d_sample_own(t, place) && (m < 0 || !g_prep->br[m].pcm || g_prep->br[m].frames != d_sample_frames(t, place)))
            return refuse(r, "There was no memory to copy that sound");
        used = au_used(to);
        for (pass = 0; pass < 2 && g_br[i].dest < 0; pass++)     /* one that holds nothing, then one that holds a sound no clip plays */
            for (j = 0; j < 16; j++) {
                const char *const path = P.t[to].slot[j].path;
                const int empty = (!path[0] || !strcmp(path, "builtin:16")) && !d_sample_own(to, j) && !fd_host_slot_waiting(to, j);
                if (!((used | taken[to]) >> j & 1) && (pass || empty)) {
                    g_br[i].dest = (int8_t)j, taken[to] |= 1u << j;
                    break;
                }
            }
        if (g_br[i].dest < 0)
            return refuse(r, "That track's sixteen sounds are all in use. Empty a clip there");
    }
    g_nbr = n < 0 ? 0 : n;
    return 1;
}
/* the au of a clip pasted from copy i onto track `to`, once au_ready has found the places and before au_bring fills them; -1: as au_land leaves it */
int cx_held_dest(int i, int to)
{
    int t, m;
    const int p = held_src(i, &t);
    if (p < 0 || !g_hs[i].lost)
        return -1;
    if (t == to)
        return p + 1;
    for (m = 0; m < g_nbr; m++)
        if (g_br[m].q.t == t && g_br[m].q.place == p && g_br[m].q.to == to)
            return g_br[m].dest + 1;
    return -1;
}
static void au_bring(void)
{
    int i;
    for (i = 0; i < g_nbr; i++) {
        const int t = g_br[i].q.t, place = g_br[i].q.place, to = g_br[i].q.to, j = g_br[i].dest, m = g_br[i].from;
        if (!g_br[i].put)
            continue;
        g_br[i].put = 0;
        slot_keep("MOVE CLIP", to, j);
        P.t[to].slot[j] = P.t[t].slot[place], P.t[to].slot[j].id = P.t[to].slot[j].sid = 0;
        d_sample_copy2(t, place, to, j, m >= 0 ? g_prep->br[m].pcm : 0, m >= 0 ? g_prep->br[m].frames : 0);
        if (m >= 0)
            g_prep->br[m].pcm = 0;                      /* (the sampler's now, or let go there) */
        if (fd_host_slot_waiting(t, place))
            fd_host_slot_sound(to, j);                  /* (not read yet: read for this place too) */
        touch_track(to);
    }
}
/* clip cl, come from track `from`, is on track `to`: it plays its sound where that is now, and by the LOOP values it was played by */
static void au_land(fd_clip *cl, int from, int to)
{
    int i;
    if (from == to || from < 0 || from >= FD_NT || to < 0 || to >= FD_NT || P.t[from].type != TY_AUDIO || P.t[to].type != TY_AUDIO)
        return;
    if (!cl->lpon)
        memcpy(cl->lp, P.t[from].synth, sizeof cl->lp), cl->lpon = 1;
    for (i = 0; i < g_nbr && cl->au; i++)
        if (g_br[i].q.t == from && g_br[i].q.to == to && g_br[i].q.place == cl->au - 1) {
            cl->au = (uint8_t)(g_br[i].dest + 1);
            return;
        }
}

/* The commands fd_cmd_prepare does anything for: a sound copied, made anew or stored in a file, memory taken, a text
 * read. An asker that holds the lock the sound is made under gives it back for that long (core/app.c fd_ctl_cmd,
 * docs/M0-AUDIT.md 159). Kept beside fd_cmd_prepare: a command it comes to do work for is named here too. */
int fd_cmd_heavy(const fd_cmd *k)
{
    switch (k->op) {
    case FC_PROJECT_LOAD: case FC_PAD_SAMPLE: case FC_PREVIEW: case FC_AUDIO_REC: case FC_SAMPLE_EDIT: case FC_AUDIO_SLICE:
    case FC_PAD_BAKE: case FC_PAD_COPY: case FC_PAD_STACK: case FC_TRACK_COPY: case FC_GRAB: case FC_SOUNDS_CLEAN:
    case FC_PRESET_LOAD: case FC_KIT_LOAD:
        return 1;
    case FC_PAD_FILE:                                   /* (for a radio's station it is read then: how long it is decides whether it can be kept) */
        return k->t >= 0 && k->t < FD_NT && RADIO(k->t);
    case FC_CLIP_MOVE: case FC_CLIP_COPY: case FC_CLIP_PUT: case FC_ARR_LAY: case FC_ARR_EDIT: case FC_SCENE_OP: {      /* (an audio clip's to another track: its sound is copied, 604) */
        au_need q[NBR];
        return au_needs(k, 0, 0, q) != 0;
    }
    case FC_ARR_GROUP:
        return (k->a < 2 && k->d) || AG_PUT(k->a);
    default:
        return 0;
    }
}
/* The commands of playing: a note, the clock, a clip launched, a value turned, a thing chosen or muted. None can
 * change which devices the project has, so the Move's controls give them at once, whatever a page is being shown
 * (core/app.c fd_ctl_cmd). A command not named here waits its turn there: when in doubt it is not named. */
int fd_cmd_plays(const fd_cmd *k)
{
    switch (k->op) {
    case FC_PAD: case FC_PLAY: case FC_LAUNCH: case FC_SCENE: case FC_STOP_ALL: case FC_FILL: case FC_AUDITION: case FC_PARAM_SET:
    case FC_TEMPO: case FC_TRACK_MUTE: case FC_TRACK_SOLO: case FC_PAD_SELECT: case FC_TRACK_CHOOSE: case FC_DEVICE_CHOOSE:
    case FC_PAD_MUTE: case FC_PAD_SOLO: case FC_TRACK_ARM:
        return 1;
    default:
        return 0;
    }
}

/* A sound's numbers as they came from a page: one that is none, or past all sense, would stay in every echo and filter it reached, and the sound with it, for good (723) */
static void pcm_take(float *to, const void *from, int n)
{
    int i;
    memcpy(to, from, sizeof(float) * (size_t)n);
    for (i = 0; i < n; i++)
        if (!(fabsf(to[i]) <= 100.0f))                  /* (forty dB over full: a NaN is not under it either) */
            to[i] = isnan(to[i]) ? 0 : to[i] > 0 ? 100.0f : -100.0f;
}
void fd_cmd_prepare(const fd_cmd *k, const void *blob, int nblob, fd_prep *p)
{
    memset(p, 0, sizeof *p);
    au_prepare(k, blob, nblob, p);
    if (k->op == FC_PROJECT_LOAD) {                     /* the text into a project of its own: a megabyte, and the parsing */
        p->proj = malloc(sizeof(fd_project));
        p->proj_ok = p->proj && blob && nblob >= 2 && st_from_text(p->proj, blob, (size_t)nblob);
        p->lost = p->proj_ok ? st_lost() : 0, p->notes = p->proj_ok ? st_notes() : 0;
    } else if (k->op == FC_PAD_SAMPLE) {                /* the sound into memory of its own */
        const int two = k->d == 2, frames = (nblob - 24) / (two ? 8 : 4);
        const int fold = two && k->t >= 0 && k->t < FD_NT && P.t[k->t].type == TY_AUDIO;     /* an audio track's clip plays one channel: two are made one */
        if (blob && frames >= 2 && frames <= FD_SR * (k->t >= 0 && k->t < FD_NT && P.t[k->t].type == TY_AUDIO ? FD_SND_SECS_AU : FD_SND_SECS) && (p->pcm = malloc(sizeof(float) * (size_t)(frames + 4) * (two ? 2 : 1)))) {
            memcpy(p->name, blob, 24);
            p->name[23] = 0;
            pcm_take(p->pcm, (const char *)blob + 24, frames);
            memset(p->pcm + frames, 0, sizeof(float) * 4);
            p->frames = frames, p->ch = two && !fold ? 2 : 1;
            if (two) {                                  /* the right channel's frames come after the left's (docs/M0-AUDIT.md 85) */
                int i;
                pcm_take(p->pcm + frames + 4, (const char *)blob + 24 + sizeof(float) * (size_t)frames, frames);
                memset(p->pcm + 2 * frames + 4, 0, sizeof(float) * 4);
                for (i = 0; fold && i < frames; i++)
                    p->pcm[i] = (p->pcm[i] + p->pcm[frames + 4 + i]) * 0.5f;
            }
            if (!fd_host_keep2(p->name, p->pcm, p->ch == 2 ? p->pcm + frames + 4 : 0, frames, p->ref, sizeof p->ref))      /* it has no source to point at: stored with the project, where the host has files */
                p->ref[0] = 0;
        }
#ifndef FD_NO_FS
    } else if (k->op == FC_PAD_FILE && k->t >= 0 && k->t < FD_NT && RADIO(k->t)) {
        char nm[sizeof P.t[0].slot[0].path];
        fd_samp s;
        if (blob && nblob > 0 && nblob < (int)sizeof nm) {
            name_from(nm, sizeof nm, blob, nblob);
            if (strncmp(nm, "builtin:", 8) && d_sample_read(nm, &s)) {
                if (s.r && s.r != s.d + s.n + 4)        /* (a file shorter than it says) */
                    memmove(s.d + s.n + 4, s.r, sizeof(float) * (size_t)(s.n + 4));
                p->pcm = s.d, p->frames = s.n, p->ch = s.r ? 2 : 1, p->rate = s.rate, memcpy(p->name, s.name, sizeof p->name);
            }
        }
#endif
    } else if (k->op == FC_PREVIEW && k->a) {           /* a sound to hear once: into memory of its own, at most twenty seconds */
        const int frames = nblob / 4 > FD_SR * 20 ? FD_SR * 20 : nblob / 4;
        if (blob && frames >= 2 && (p->pcm = malloc(sizeof(float) * (size_t)(frames + 4)))) {
            pcm_take(p->pcm, blob, frames);
            memset(p->pcm + frames, 0, sizeof(float) * 4);
            p->frames = frames;
        }
    } else if (k->op == FC_AUDIO_REC && k->a == 1 && k->v == 3) {       /* a scene for a station (808): as long as it is, and a little */
        const int six = k->t >= 0 && k->t < FD_NT ? rx_scene_bars(k->t, k->c) * 16 : 0, cap = (int)((double)six * 15 / (double)P.bpm * FD_SR) + 1024;
        if (six && (p->pcm = calloc((size_t)(cap + 4), sizeof(float))))
            p->frames = cap;
    } else if (k->op == FC_AUDIO_REC && k->a == 1) {    /* a recording begun: the most it can hold, silent. Where memory is locked (the Move) every page of it is there once it is taken, here, not found missing while it records */
        int cap = FD_SR * (k->c < 0 ? FD_SND_SECS_AU : FD_SND_SECS);      /* (onto a timeline: four minutes, 593; where there is no room for that, what there is) */
        while (!(p->pcm = malloc(sizeof(float) * (size_t)(cap + 4))) && cap > FD_SR * FD_SND_SECS)
            cap /= 2;
        if (p->pcm) {
#ifndef __EMSCRIPTEN__                                  /* (in a page this is the thread that makes the sound, and clearing four minutes would be heard; the recorder writes its own silence, 593) */
            memset(p->pcm, 0, sizeof(float) * (size_t)(cap + 4));
#endif
            p->frames = cap;
        }
    } else if (k->op == FC_AUDIO_REC && k->a == 3) {    /* a recording put away: a copy just its size, stored where the host has files */
        const fd_rec *q = rc_get();                     /* it is whole, and nothing of it changes until this command has been */
        const int n = q->sound_n;
        if (q->sc) {                                    /* (a scene for a station, 808: exactly its bars, both its ends let down where they may not be silent) */
            const int all = (int)lround((double)q->ln * 15 / (double)q->bpm * FD_SR);
            int i;
            if (q->state == RC_DONE && !q->dead && n > 128 && all > 128 && (p->pcm = calloc((size_t)(all + 4), sizeof(float)))) {
                const int m = n < all ? n : all;
                memcpy(p->pcm, q->buf, sizeof(float) * (size_t)m);
                for (i = 0; i < 64; i++) {
                    p->pcm[m - 1 - i] *= (float)i / 64.0f;
                    if (q->was)                         /* (something may still have rung as it began) */
                        p->pcm[i] *= (float)i / 64.0f;
                }
                p->frames = all, snprintf(p->name, sizeof p->name, "%s", q->name);
                if (!fd_host_keep(p->name, p->pcm, all, p->ref, sizeof p->ref))
                    p->ref[0] = 0;
            }
            return;
        }
#ifdef __EMSCRIPTEN__
        if (q->state == RC_DONE && !q->dead && n > FD_SR * FD_SND_SECS && n <= q->cap) {       /* (nor is so long a one copied there: the place keeps the memory it was recorded in) */
            if (!fd_host_keep(q->name, q->buf, n, p->ref, sizeof p->ref))
                p->ref[0] = 0;
        } else
#endif
        if (q->state == RC_DONE && !q->dead && n > 1 && n <= q->cap && (p->pcm = malloc(sizeof(float) * (size_t)(n + 4)))) {
            memcpy(p->pcm, q->buf, sizeof(float) * (size_t)n);
            memset(p->pcm + n, 0, sizeof(float) * 4);
            p->frames = n;
            snprintf(p->name, sizeof p->name, "%s", q->name);
            if (!fd_host_keep(p->name, p->pcm, n, p->ref, sizeof p->ref))
                p->ref[0] = 0;
        }
    } else if (k->op == FC_SAMPLE_EDIT) {               /* the sound made anew from itself, in memory of its own (docs/M0-AUDIT.md 88) */
        const int au = k->t >= 0 && k->t < FD_NT && P.t[k->t].type == TY_AUDIO;
        int ns = 0, ne = 0, ch = 1, i, to = -1;
        const int slot = au ? audio_edit(k, &to) : edit_place(k);
        int n = slot < 0 || P.t[k->t].slot[slot].src != SRC_SAMPLE ? 0 : au ? d_sample_frames(k->t, slot) : d_sample_points(k->t, slot, &ns, &ne);
        if (au && to < 0)
            n = 0;
        if (au && n >= 2) {                             /* an audio clip: the stretch of the sound it plays */
            const fd_clip *cl = &P.t[k->t].clip[k->c];
            ns = (int)(cl->as * (float)n), ne = (int)(cl->ae * (float)n + 0.5f);
            ns = ns < 0 ? 0 : ns > n - 2 ? n - 2 : ns, ne = ne > n ? n : ne < ns + 2 ? ns + 2 : ne;
        }
        if (n >= 2 && k->b == 0 && (ns > 0 || ne < n))
            p->pcm = d_sample_part(k->t, slot, ns, ne, &ch), p->frames = ne - ns;
        else if (n >= 2 && k->b == 1 && (p->pcm = d_sample_part(k->t, slot, 0, n, &ch))) {
            float pk = 0;
            p->frames = n;
            for (i = 0; i < (n + 4) * ch; i++)
                if (fabsf(p->pcm[i]) > pk)
                    pk = fabsf(p->pcm[i]);
            if (pk < 0.00001f || (pk > 0.999f && pk < 1.001f))      /* silent, or as loud as can be already: left alone */
                free(p->pcm), p->pcm = 0;
            else
                for (i = 0; i < (n + 4) * ch; i++)
                    p->pcm[i] /= pk;
        }
        if (p->pcm) {
            p->ch = ch, p->ea = n, p->eb = ns;
            snprintf(p->name, sizeof p->name, "%.18s %s", d_sample_name(k->t, slot)[0] ? d_sample_name(k->t, slot) : "SOUND", k->b ? "NORM" : "TRIM");
            if (!fd_host_keep2(p->name, p->pcm, ch == 2 ? p->pcm + p->frames + 4 : 0, p->frames, p->ref, sizeof p->ref))
                p->ref[0] = 0;
        }
    } else if (k->op == FC_AUDIO_SLICE) {               /* a slice of an audio clip's stretch, in memory of its own (docs/M0-AUDIT.md 122) */
        const int cnt = k->d >> 8, i = k->d & 255;
        if (k->t >= 0 && k->t < FD_NT && k->c >= 0 && k->c < FD_NCA && P.t[k->t].type == TY_AUDIO && P.t[k->t].clip[k->c].au && cnt >= 1 && cnt <= 32 && i < cnt) {
            const fd_clip *cl = &P.t[k->t].clip[k->c];
            const int slot = cl->au - 1, n = P.t[k->t].slot[slot].src == SRC_SAMPLE ? d_sample_frames(k->t, slot) : 0;
            const double a0 = (double)cl->as * n, b0 = (double)cl->ae * n;
            int ns = (int)(a0 + (b0 - a0) * i / cnt), ne = (int)(a0 + (b0 - a0) * (i + 1) / cnt), ch = 1;
            ns = ns < 0 ? 0 : ns, ne = ne > n ? n : ne;
            if (n >= 2 && ne >= ns + 2 && (p->pcm = d_sample_part(k->t, slot, ns, ne, &ch))) {
                p->frames = ne - ns, p->ch = ch;
                snprintf(p->name, sizeof p->name, "%.18s %d", d_sample_name(k->t, slot)[0] ? d_sample_name(k->t, slot) : "SLICE", i + 1);
                if (!fd_host_keep2(p->name, p->pcm, ch == 2 ? p->pcm + p->frames + 4 : 0, p->frames, p->ref, sizeof p->ref))
                    p->ref[0] = 0;
            }
        }
    } else if (k->op == FC_PAD_BAKE && k->b < 2) {      /* a pad baked: the most it can hold, silent */
        const int cap = FD_SR * 30, two = (k->d >> 8) & 1;
        if ((p->pcm = malloc(sizeof(float) * (size_t)(cap + 4) * (two ? 2 : 1)))) {
            memset(p->pcm, 0, sizeof(float) * (size_t)(cap + 4) * (two ? 2 : 1));
            p->frames = cap, p->ch = two ? 2 : 1;
        }
    } else if (k->op == FC_PAD_BAKE && k->b == 2) {     /* a baked pad put away: a copy just its size, its end let down, stored where the host has files */
        const float *buf, *bufr;
        const int ch = d_bake_ch(&bufr);
        int bt, bp, n, i, c;
        if (d_bake(&bt, &bp, 0, &buf, &n) == 2 && n > 64 && (p->pcm = malloc(sizeof(float) * (size_t)(n + 4) * (size_t)ch))) {
            /* A new sampler plays a sound at 0.8 * 0.8 * 0.9 of what it holds (dsp.c, smp_set), and a hit as hard as
             * the pad was struck plays it at that hit's own share: written that much hotter, a hit that hard on the
             * baked pad is as loud as it was on the pad */
            const float hv = (float)d_bake_vel() / 127.0f, g = 1.0f / (0.8f * 0.8f * 0.9f * hv * hv);
            for (c = 0; c < ch; c++) {
                float *o = p->pcm + c * (n + 4);
                const float *in = c ? bufr : buf;
                for (i = 0; i < n; i++)
                    o[i] = in[i] * g;
                memset(o + n, 0, sizeof(float) * 4);
                for (i = 0; i < 256 && i < n; i++)
                    o[n - 1 - i] *= (float)i / 256.0f;
            }
            p->frames = n, p->ch = ch;
            snprintf(p->name, sizeof p->name, "%.19s BK", P.t[bt].type == TY_KIT ? d_sample_name(bt, bp)[0] && P.t[bt].slot[bp].src == SRC_SAMPLE ? d_sample_name(bt, bp) : "PAD" : "PAD");
            if (!fd_host_keep2(p->name, p->pcm, ch == 2 ? p->pcm + n + 4 : 0, n, p->ref, sizeof p->ref))
                p->ref[0] = 0;
        }
    } else if (k->op == FC_PAD_COPY || k->op == FC_PAD_STACK) {     /* the copy of the pad's sound, where it has one of its own */
        if (k->t >= 0 && k->t < FD_NT && k->a >= 0 && k->a < FD_NPAD) {
            int i;
            p->pcm = d_sample_dup(k->t, k->a, &p->frames);
            for (i = 1; i < m_lay_n(&P.t[k->t], k->a) && i < FD_NLAY; i++)     /* .. and of each of its further layers' */
                p->lpcm[i - 1] = d_sample_dup(k->t, m_lay_slot(&P.t[k->t], k->a, i), &p->lframes[i - 1]), p->nlp = i;
        }
    } else if (k->op == FC_TRACK_COPY) {
        if (k->t >= 0 && k->t < FD_NT && k->a >= 0 && k->a < FD_NT && k->a != k->t) {
            int i;
            for (i = 0; i < FD_NSLOT && i < 48; i++)
                p->tpcm[i] = d_sample_dup(k->a, i, &p->tframes[i]);
        }
    } else if (k->op == FC_GRAB) {                      /* the bars copied out of the ring, and stored with the project where the host has files */
        static int count;
        p->bars = rc_grab(k->b, &p->pcm, &p->frames);
        if (p->bars) {
            p->ch = 2;
            count = count % 99 + 1;
            snprintf(p->name, sizeof p->name, "GRAB %d", count);
            if (!fd_host_keep2(p->name, p->pcm, p->pcm + p->frames + 4, p->frames, p->ref, sizeof p->ref))
                p->ref[0] = 0;
        }
    } else if (k->op == FC_SOUNDS_CLEAN)
        p->names = malloc((size_t)FD_NT * FD_NSLOT * 64);
    else if (k->op == FC_PRESET_LOAD) {                 /* its text read here: the change itself reads nothing */
        if (!blob || nblob < 2 || !st_preset_parse(blob, (size_t)nblob, &p->ptype, p->pvals, &p->ppreset, p->ppath, sizeof p->ppath, p->why, sizeof p->why))
            p->ptype = 0;
        else {
            st_text_name(blob, (size_t)nblob, p->pname, sizeof p->pname);
            p->has_pool = st_preset_pool(blob, (size_t)nblob, p->ppool);
            if ((p->pzones = calloc(1, sizeof(fd_track))) != 0 && !st_preset_zones(blob, (size_t)nblob, p->pzones) && !st_preset_qseq(blob, (size_t)nblob, p->pzones))
                free(p->pzones), p->pzones = 0;         /* (ZONES' zones, or QUARTET's sequences: 9.12) */
            p->has_blob = st_preset_blob(blob, (size_t)nblob, p->pblob);
            if (k->b & 1) {                             /* a synth's chain: its effects and mappings as well (docs/M0-AUDIT.md 139) */
                p->proj = malloc(sizeof(fd_project));
                p->kit_ok = p->proj && st_chain_parse(blob, (size_t)nblob, p->proj, &p->kit_left);
                p->rack = p->kit_ok && st_text_rack(blob, (size_t)nblob);
            }
        }
    } else if (k->op == FC_KIT_LOAD) {
        p->proj = malloc(sizeof(fd_project));
        p->kit_ok = p->proj && blob && nblob >= 2 && st_kit_parse(blob, (size_t)nblob, p->proj, &p->kit_left);
        if (p->kit_ok)
            st_text_name(blob, (size_t)nblob, p->pname, sizeof p->pname);
        p->rack = p->kit_ok && st_text_rack(blob, (size_t)nblob);
        p->fxr = p->kit_ok ? st_text_effects(blob, (size_t)nblob) : 0;
    }
}
void fd_cmd_finish(fd_prep *p)
{
    if (p->names && p->names_ok)                        /* the change was made: the stored files nothing names any more go */
        fd_host_clean(p->names, p->nnames);
    free(p->names), p->names = 0;
    free(p->proj), free(p->pcm), free(p->pzones);       /* what the command did not take */
    p->proj = 0, p->pcm = 0, p->pzones = 0;
    {
        int i;
        for (i = 0; i < 7; i++)
            free(p->lpcm[i]), p->lpcm[i] = 0;
        for (i = 0; i < 48; i++)
            free(p->tpcm[i]), p->tpcm[i] = 0;
        for (i = 0; i < NBR; i++)
            free(p->br[i].pcm), p->br[i].pcm = 0;
        p->nbr = 0;
        p->nlp = 0;
    }
    d_trash_empty();                                    /* and the sounds it replaced */
    x_provide();                                        /* and a large effect's state is made ready for the next one that wants it */
}
void el_settle(void);
void wv_settle(void);
/* a name given to what a BRACKISH holds, by hand or by a preset: it is no longer a throw of the dice, nor so many nudges from one (751) */
static void bk_named(fd_track *k)
{
    if (k->type == TY_SYNTH && k->engine == EN_BRACKISH)
        memset(k->sblob, 0, sizeof k->sblob[0] * BK_BLOB);
    if (k->type == TY_SYNTH && k->engine == EN_BADREC)  /* (its universe is part of its sound and stays; no nudges since) */
        k->sblob[RXB_NUDGES] = 0;
}
int fd_cmd_apply(const fd_cmd *k, const void *blob, int nblob, fd_reply *r)
{
    fd_prep p;
    int i;
    fd_cmd_prepare(k, blob, nblob, &p);
    i = fd_cmd_apply2(k, blob, nblob, &p, r);
    fd_cmd_finish(&p);
    x_settle();                                         /* one thread does everything here: a device the command made has its state before the next sound */
    el_settle();                                        /* .. and an ELASTICAT the copy of the sound it reads (elasti.c) */
    wv_settle();                                        /* .. and a WAVES its tables (waves.c) */
    rx_settle();                                        /* .. and a BAD RECEPTION where its kept sounds are struck (badrec_kept.c) */
    return i;
}

/* the track commands a strip's clip takes at t = FD_NT + s (255): what the track's Loop and steps send */
static int sx_clip_op(const fd_cmd *k)
{
    switch (k->op) {
    case FC_CLIP_SPAN: case FC_CLIP_LOOP: case FC_STEP_CLEAR: case FC_NOTE_PUT: case FC_CLIP_OP: case FC_TRIG_SET: case FC_NOTE_EDIT: case FC_NOTE_DEL:
    case FC_NOTE_TOGGLE: case FC_STEP_UNSET: case FC_PARAM_UNLOCK: case FC_UNDO_MARK: case FC_LOCK_CARRY: case FC_LANE_MODE:     /* (the page's steps on a strip, 266; its lanes' play modes, 271) */
    case FC_LAUNCH: case FC_CLIP_LAUNCH: case FC_CLIP_COPY: case FC_CLIP_NAME: case FC_CLIP_LEN:     /* (its clips launched, set, copied, named and made, as a track's: 274) */
    case FC_CLIP_HOLD: case FC_CLIP_PUT:                /* (its clip copied or cut and pasted by the keys, as a track's: 366) */
    case FC_CLIP_MOVE:                                  /* (its clip dragged to another slot, as a track's: 369) */
    case FC_ARR_PUT: case FC_ARR_DEL: case FC_ARR_MOVE: case FC_ARR_LANE: case FC_ARR_LAY: case FC_ARR_EDIT: case FC_ARR_VIEW:     /* (its timeline, as a track's: 515) */
    case FC_ARR_ALANE: case FC_ARR_SPAN: case FC_LANE_TOUCH:   /* (its lanes: 516, 518) */
    case FC_ARR_RAMP:                                   /* (a ramp in one of them: 612) */
    case FC_ARR_NEW:                                    /* (a new empty clip of its own: 613) */
    case FC_TRACK_COPY:                                 /* (a return made a copy of the other whole: 276) */
    case FC_STEP_TOOL:                                  /* (the Move's clip tools on a return's or the master's clip: 278) */
    case FC_KIT_LOAD:                                   /* (an effects rack loaded on a return or the master: 281; any other kit or rack is refused there) */
    case FC_FN:                                         /* (QUANTIZE, HUMANIZE, SWING and LENGTH on a return's or the master's clip: 280) */
    case FC_NOTE_SHAPE: case FC_SHAPE_DEF:              /* (refused in words: its steps play no notes, 809) */
        return 1;
    case FC_PARAM_SET:                                  /* a clip's own values (its speed, feel, length, direction), or a lock on a step by its device's id */
        return (k->dv == DV_SEQ && k->a >= CL_SPEED && k->d <= 0) || (k->b >= 0 && k->d != 0);
    default:
        return 0;
    }
}
int fd_cmd_apply2(const fd_cmd *k, const void *blob, int nblob, fd_prep *prep, fd_reply *r)
{
    fd_reply none;
    const int t = k->t, c = k->c, di = def_of(k->op);
    int i;
    const char *const what = g_what;
    g_what = 0;
    if (!r)
        r = &none;
    memset(r, 0, sizeof *r);
    r->seq = k->seq, r->rev = g_rev;
    if (k->op == FC_LOCK_CARRY) {                       /* a lock pasted from another lane owner: carried by the shared rule, then set as any lock is (266). Done
                                                           first, so that what is kept and replayed is the PARAM_SET it becomes */
        fd_cmd k2 = *k;
        uint32_t in;
        int pa;
        if (!r_lock_carry(&P, k->pad, t, (uint32_t)k->d, k->a, &in, &pa))
            return refuse(r, "That track has no device of that kind: the lock is dropped");
        k2.op = FC_PARAM_SET, k2.dv = -1, k2.pad = -1, k2.a = pa, k2.d = (int)in;
        return fd_cmd_apply2(&k2, blob, nblob, prep, r);
    }
    if (fd_cmd_tap && !(k->op == FC_CAPTURE && k->a == 0 && nblob < 8))      /* a capture is told with its notes, below */
        fd_cmd_tap(k, blob, nblob);
    if (di < 0)
        return refuse(r, "No such command");
    if (DEF[di].needs >= NT && (t < 0 || t >= FD_NT) && !((k->op == FC_MAP || k->op == FC_MACRO || k->op == FC_MOD || sx_clip_op(k)) && SXT(t)))
        return refuse(r, "No such track");             /* (MAP, MACRO and MOD take a strip too, at FD_NT + s: part 37, 248; and its clip's commands, 255) */
    if (DEF[di].needs == NTC && (c < 0 || c >= FD_NCA))
        return refuse(r, "No such clip");
    g_touched = 0;
    g_busy = 1;                                         /* until the change is marked for saving too: st_mark asks whether a command made it */
    g_prep = prep, g_name = what, g_nbr = 0;
    i = apply(k, blob, nblob, r);
    u_own_seal(i);
    {   /* another clip lies there now: its first edit is a step of undo, even where its notes are those last marked in that slot (595) */
        int h, c2;
        for (h = 0; h < FD_NT + 3; u_own_put[h++] = 0)
            for (c2 = FD_NC; u_own_put[h] && c2 < FD_NCA; c2++)
                if (u_own_put[h] >> (c2 - FD_NC) & 1) {
                    if (h < FD_NT) g_markh[h][c2] = 0;
                    else g_markhs[h - FD_NT][c2] = 0;
                }
    }
    if (!i && r->code == FD_OK)                         /* not done: never answered as done, whatever path it left by (488) */
        r->code = FD_E_REFUSED;
    own_gone();
    if (i && g_touched && Q.playing) {                  /* a timeline changed under a track that follows it: its player at once (answer 14, 517) */
        int h;
        for (h = 0; h < FD_NT + 3; h++)
            q_arr_resync(h);
    }
    g_prep = 0, g_name = 0;
    if (i && (k->op == FC_ENGINE || k->op == FC_PRESET_LOAD || k->op == FC_UNDO || k->op == FC_KIT_LOAD || k->op == FC_TRACK_COPY || k->op == FC_MIDI_FX
              || k->op == FC_INSERT_SET || k->op == FC_MOD)) {   /* a macro keeps its hold on what it holds, whatever a preset, undo or a device put there (7.4, review A4) */
        int tt;
        for (tt = 0; tt < FD_NT; tt++)
            m_mac_apply(&P, tt, -1);
    }
    if (g_touched) {
        const uint32_t next = P.next_id;
        m_ids_fix(&P);                                  /* a device the command made has no id until now */
        if (P.next_id != next)
            g_dirty.project = 1;                        /* the next id to give is the project's own value */
        g_rev++;
        rm_dirty();                                     /* what the project costs is reckoned again */
        st_mark();                                      /* to be saved, where the platform saves */
    }
    g_busy = 0;
    r->rev = g_rev;
    return i;
}

static int g_putback;                                   /* a value is being put back where the recording found it: no turn of a hand (756) */
static void rl_end(void)
{
    int i;
    q_touch_end();                                      /* (the values held for the lanes let go too: their lanes play what they had, 518) */
    for (i = 0; i < 8; i++)                             /* (.. a strip's as it was before the take) */
        if (g_sxr[i].on) {
            g_sxr[i].on = 0;
            dev_set(0, g_sxr[i].dv, g_sxr[i].id, g_sxr[i].base);
            g_dirty.project = 1, g_touched = 1;
        }
    for (i = 0; i < NRL; i++)
        if (g_rl[i].on) {
            fd_cmd q;
            fd_reply rr;
            memset(&q, 0, sizeof q), memset(&rr, 0, sizeof rr);
            g_rl[i].on = 0;
            q.op = FC_PARAM_SET, q.flags = FD_CF_CONT, q.t = g_rl[i].t, q.c = -1, q.dv = -1, q.pad = -1;
            q.a = g_rl[i].param, q.b = -2, q.d = (int32_t)g_rl[i].inst, q.v = g_rl[i].base;
            g_putback = 1;
            apply(&q, 0, 0, &rr);                       /* (a device that has gone since is refused, and that is all) */
            g_putback = 0;
        }
}
void fd_rec_off(void) { rl_end(); }

/* ------------------------------------------------------------------ a scene's row (docs/mockups/session/NOTES.md 3)
 * COPY remembers a row: its name and the slot on every track, as they are then. PASTE OVER IT, INSERT A SCENE and
 * DELETE are each a step of undo, kept here (u_push_row with its place): the op, its row, and what it took away. A
 * clip that moves with its row plays on; the arrangement's items, the clip a track has chosen and what it plays or
 * waits to play follow their clips */
typedef struct { uint8_t t; fd_arr a; } rowitem;
typedef struct { int used, op, k; fd_clip clip[FD_NT], sclip[3]; char name[12]; int ni; rowitem item[(FD_NT + 3) * FD_NARR]; uint8_t sb[FD_NT + 3][FD_NCO], sa[FD_NT + 3][FD_NCO];     /* (item, sb, sa: the strips' timelines too, t FD_NT + s: 515) */
                 uint8_t usel[FD_NT + 3], usela[FD_NT + 3], uused[FD_NT + 3], umark[FD_NT + 3], ulast[FD_NT + 3]; } rowsnap;     /* (usel ..: a row put in, as its undo found it: 501; ulast: row 16's marks as a delete's undo found them, 642) */     /* (sclip: the returns' and the master's clips in the row, as the tracks': BETA-18-REVIEW B2, 292) */
#define NRSN 13                                         /* (one more than the journal holds: a slot is free whenever one is wanted) */
static rowsnap RSN[NRSN];
static struct { int has; fd_clip clip[FD_NT], sclip[3]; char name[12]; } g_rowcb;
void rows_forget(void) { g_rowcb.has = 0; }             /* a copied scene is forgotten with its project, as a held clip is (the owner's answer 8, 500) */
static int held_place(int i, int *t)
{
    int au;
    if (i < HS_ROW)
        *t = clip_held_t(), au = *t >= 0 && *t < FD_NT ? clip_held_au(*t) : 0;
    else if (i < HS_GRP)
        *t = i - HS_ROW, au = g_rowcb.has ? g_rowcb.clip[*t].au : 0;
    else
        i -= HS_GRP, *t = g_ahold.of[i].t, au = g_ahold.n && i < g_ahold.nc && *t < FD_NT ? g_aholdc[i].au : 0;
    return au ? (au - 1) & 15 : -1;
}
/* every own clip's session clip (src), every track's: kept before and after a row put in or taken out, which an undo and a redo give back (500) */
static void row_src_take(uint8_t (*o)[FD_NCO])
{
    int t, i;
    for (t = 0; t < FD_NT + 3; t++)
        for (i = 0; i < FD_NCO; i++)
            o[t][i] = m_tclips(&P, t)[FD_NC + i].src;
}
static void row_src_put(uint8_t (*o)[FD_NCO])
{
    int t, i;
    for (t = 0; t < FD_NT + 3; t++)
        for (i = 0; i < FD_NCO; i++)
            m_tclips(&P, t)[FD_NC + i].src = o[t][i];
}
static int row_holds(int k)                             /* a clip, a name, or an item of the arrangement in row k */
{
    int t, i;
    if (P.scene[k][0])
        return 1;
    for (t = 0; t < 3; t++)                             /* (a return's or the master's clip there: 292) */
        if (P.sclip[t][k].used)
            return 1;
    for (t = 0; t < FD_NT + 3; t++) {                   /* (a strip's items too: 515) */
        if (t < FD_NT && P.t[t].clip[k].used)
            return 1;
        for (i = 0; i < m_tl(&P, t)->na; i++)
            if (m_tl(&P, t)->arr[i].clip == k)
                return 1;
    }
    return 0;
}
/* a play head's clip and the clip waiting to start, a track's or a strip's (FD_NT + s), from row `from` on, moved by `by`: one moved past
 * the last row is no clip of the session any more (a track's sixteenth up is an own clip of the timeline, a strip's the next strip's), so
 * that play head stops and that wait ends (BETA-18-REVIEW-2 S4, docs/M0-AUDIT.md 314) */
/* is clip c a session clip of row `from` or below? An own clip, 16 and up (the timeline's), is no row's and never moves with the rows
 * (BETA-18-REVIEW-3 U4, docs/M0-AUDIT.md 327) */
static int row_moves(int c, int from) { return c >= from && c < FD_NC; }
static void row_head(int h, int from, int by)
{
    fd_play *p = h < FD_NT ? &Q.tr[h] : &Q.sx[(h - FD_NT) % 3];
    int off = 0;
    if (h < FD_NT)
        q_rec_shift(h, from, by);                       /* a new clip being recorded goes on in its clip, which moved (383) */
    if (row_moves(p->queued, from)) {
        off = p->queued + by < 0 || p->queued + by >= FD_NC;
        p->queued = (int8_t)(off ? -1 : p->queued + by);
    }
    if (row_moves(p->clip, from)) {
        if (p->clip + by >= 0 && p->clip + by < FD_NC)
            p->clip = (int8_t)(p->clip + by);
        else
            q_stop_now(h);
    }
    if (off && p->clip >= (h < FD_NT ? 0 : FD_NC) && p->clip < FD_NCA && !m_tclips(&P, h)[p->clip].used)
        launch_at(h, -1, q_when(h, -1));                /* (that wait was all that let it play on a slot emptied before: it stops at its launch time, as row_unwait has it, 690) */
}
static void row_tl(int t, int from, int by)             /* .. its timeline's: its items and its own clips' session clips (a strip's too, FD_NT + s: 515) */
{
    fd_tline *const tl = m_tl(&P, t);
    fd_clip *const cl = m_tclips(&P, t);
    int i;
    for (i = 0; i < tl->na; i++)
        if (row_moves(tl->arr[i].clip, from))           /* (a session clip's; an own clip, 16 and up, is no row's) */
            tl->arr[i].clip = (uint8_t)(tl->arr[i].clip + by);
    for (i = FD_NC; i < FD_NCA; i++)                    /* an own clip's session clip moves with its row; one pushed off the session is none (the owner's answer 5,
                                                           500) */
        if (row_moves(cl[i].src, from))
            cl[i].src = (uint8_t)(cl[i].src + by >= 0 && cl[i].src + by < FD_NC ? cl[i].src + by : 255);
}
static void row_index(int t, int from, int by)          /* every reference to a clip of track t from row `from` on moves by `by` */
{
    row_tl(t, from, by);
    row_head(t, from, by);
    if (row_moves(P.t[t].clip_sel, from) && P.t[t].clip_sel + by >= 0 && P.t[t].clip_sel + by < FD_NC)
        P.t[t].clip_sel = (uint8_t)(P.t[t].clip_sel + by);
}
static void row_sindex(int s, int from, int by)        /* a strip's references to its clips from row `from` on move by `by`, as a track's (292) */
{
    row_tl(FD_NT + s, from, by);
    row_head(FD_NT + s, from, by);
    if (row_moves(P.ssel[s], from) && P.ssel[s] + by >= 0 && P.ssel[s] + by < FD_NC)
        P.ssel[s] = (uint8_t)(P.ssel[s] + by);
}
static void row_open(int k)                             /* an empty row at k; the rows from k move down one (the last is empty) */
{
    int t;
    for (t = 0; t < FD_NT; t++) {
        memmove(&P.t[t].clip[k + 1], &P.t[t].clip[k], sizeof(fd_clip) * (size_t)(FD_NC - 1 - k));
        m_clip_init(&P.t[t].clip[k]);
        row_index(t, k, 1);
    }
    for (t = 0; t < 3; t++) {                           /* the returns' and the master's with them (292) */
        memmove(&P.sclip[t][k + 1], &P.sclip[t][k], sizeof(fd_clip) * (size_t)(FD_NC - 1 - k));
        m_clip_init(&P.sclip[t][k]);
        row_sindex(t, k, 1);
    }
    memmove(P.scene[k + 1], P.scene[k], sizeof P.scene[0] * (size_t)(FD_NC - 1 - k));
    P.scene[k][0] = 0;
}
static void row_stop(int h, int k), row_unwait(int h, int k);
/* row k's clips about to be taken out or replaced: a recording into one of them ends first, cut to its bars (383) */
static void row_rec_end(int k)
{
    const fd_cmd x = { FC_SCENE_OP, 0, 0, -1, -1, -1, -1, k, 3, 0, 0 };     /* (by the rule, as the row taken out: 497) */
    rec_end_on(&x);
}
static void row_close(int k)                            /* row k out (it holds nothing now); the rows below move up one */
{
    int t;
    row_rec_end(k);
    for (t = 0; t < FD_NT + 3; t++)                     /* what plays it stops, whoever takes it out: DELETE, or INSERT A SCENE undone (V1, 329) */
        row_stop(t, k);
    for (t = 0; t < FD_NT + 3; t++) {                   /* an own clip made from a clip of the row: its session clip none (500; a strip's too, 515) */
        int i;
        for (i = FD_NC; i < FD_NCA; i++)
            if (m_tclips(&P, t)[i].src == k)
                m_tclips(&P, t)[i].src = 255;
    }
    for (t = 0; t < FD_NT; t++) {
        memmove(&P.t[t].clip[k], &P.t[t].clip[k + 1], sizeof(fd_clip) * (size_t)(FD_NC - 1 - k));
        m_clip_init(&P.t[t].clip[FD_NC - 1]);
        row_index(t, k + 1, -1);
    }
    for (t = 0; t < 3; t++) {                           /* (292) */
        memmove(&P.sclip[t][k], &P.sclip[t][k + 1], sizeof(fd_clip) * (size_t)(FD_NC - 1 - k));
        m_clip_init(&P.sclip[t][FD_NC - 1]);
        row_sindex(t, k + 1, -1);
    }
    memmove(P.scene[k], P.scene[k + 1], sizeof P.scene[0] * (size_t)(FD_NC - 1 - k));
    P.scene[FD_NC - 1][0] = 0;
}
static void row_swap_in(rowsnap *q)                     /* what is kept and row k change places */
{
    static fd_clip tmp;
    char nm[12];
    int t;
    row_rec_end(q->k);
    for (t = 0; t < FD_NT; t++) {
        tmp = P.t[t].clip[q->k], P.t[t].clip[q->k] = q->clip[t], q->clip[t] = tmp;
        if (clip_blank(&P.t[t].clip[q->k]))             /* (nothing there now, its used mark aside, which a chosen slot has: a wait to start it is dropped, and one a new clip's
                                                           recording keeps on it, as a delete's: 643) */
            q_rec_gone(t, q->k), row_unwait(t, q->k);
        if (Q.tr[t].clip == q->k && !(P.t[t].clip[q->k].used && !m_clip_empty(&P.t[t].clip[q->k])))
            q_launch(t, -1, 1);                         /* (a slot left empty under a clip that played: the track stops) */
    }
    for (t = 0; t < 3; t++) {                           /* (the returns' and the master's too, 292) */
        tmp = P.sclip[t][q->k], P.sclip[t][q->k] = q->sclip[t], q->sclip[t] = tmp;
        if (clip_blank(&P.sclip[t][q->k]))              /* (643) */
            row_unwait(FD_NT + t, q->k);
        if (Q.sx[t].clip == q->k && !(P.sclip[t][q->k].used && !m_clip_empty(&P.sclip[t][q->k])))
            q_slaunch(t, -1, LAT_ONCE);
    }
    memcpy(nm, P.scene[q->k], sizeof nm), memcpy(P.scene[q->k], q->name, sizeof nm), memcpy(q->name, nm, sizeof nm);
}
/* row k going: a clip of it that plays stops at once; one of it only waiting to start waits no more, and the clip of another row that
 * plays goes on. A track's and a strip's (FD_NT + s) alike (BETA-18-REVIEW-2 R4, docs/M0-AUDIT.md 307) */
static void row_stop(int h, int k)
{
    const fd_play *p = h < FD_NT ? &Q.tr[h] : &Q.sx[(h - FD_NT) % 3];
    row_unwait(h, k);
    if (p->clip == k)
        q_stop_now(h);
}
static void row_unwait(int h, int k)                    /* .. the wait alone: what plays goes on (row_swap_in's too, where the row leaves no clip there: 643) */
{
    fd_play *p = h < FD_NT ? &Q.tr[h] : &Q.sx[(h - FD_NT) % 3];
    if (p->queued == k) {                               /* a wait for the row ends; one for another row's clip still starts (V2, 330) */
        p->queued = -1;
        if (p->clip >= (h < FD_NT ? 0 : FD_NC) && p->clip != k && p->clip < FD_NCA && !m_tclips(&P, h)[p->clip].used)     /* (a strip's own clip too: 554) */
            launch_at(h, -1, q_when(h, -1));            /* (.. and a track whose wait was all that let it play on a slot emptied before stops at its launch time, as
                                                           a delete's does: clip-fuzz's seed 693, 533) */
    }
}
static void row_take(rowsnap *q)                        /* DELETE: the row and its items kept, the row taken out */
{
    int t, i;
    q->ni = 0;
    row_rec_end(q->k);                                  /* (cut before it is kept: its undo gives back the clip as recorded, 383) */
    for (t = 0; t < FD_NT + 3; t++) {                   /* (what plays the row is stopped by row_close, V1, 329) */
        fd_tline *const tl = m_tl(&P, t);
        if (t < FD_NT) {
            q->clip[t] = P.t[t].clip[q->k];
            m_clip_init(&P.t[t].clip[q->k]);
        } else {                                        /* (a return's or the master's: kept as a track's, 292; its items too, 515) */
            q->sclip[t - FD_NT] = P.sclip[t - FD_NT][q->k];
            m_clip_init(&P.sclip[t - FD_NT][q->k]);
        }
        for (i = tl->na - 1; i >= 0; i--)
            if (tl->arr[i].clip == q->k) {
                q->item[q->ni].t = (uint8_t)t, q->item[q->ni++].a = tl->arr[i];
                m_arr_del(tl, i);
            }
    }
    memcpy(q->name, P.scene[q->k], sizeof q->name);
    P.scene[q->k][0] = 0;
    row_close(q->k);
}
static void row_give(rowsnap *q)                        /* DELETE undone: the row and its items back */
{
    int t, i;
    row_open(q->k);
    for (t = 0; t < FD_NT; t++)
        P.t[t].clip[q->k] = q->clip[t];
    for (t = 0; t < 3; t++)                             /* (292) */
        P.sclip[t][q->k] = q->sclip[t];
    memcpy(P.scene[q->k], q->name, sizeof q->name);
    for (i = q->ni - 1; i >= 0; i--)
        m_arr_lay(m_tl(&P, q->item[i].t), (int)q->item[i].a.at, q->item[i].a.len, q->k, q->item[i].a.off);
}
/* A row put in, undone: the chosen clips and the row's used marks as the undo found them (the row may have been chosen, and so made a clip, after it
 * was put in), and as it left them; its redo gives them back where the chosen clip is still as the undo left it (F4, 501). A track's, then a strip's */
static uint8_t *row_sel(int h) { return h < FD_NT ? &P.t[h].clip_sel : &P.ssel[h - FD_NT]; }
static uint8_t *row_used(int h, int k) { return h < FD_NT ? &P.t[h].clip[k].used : &P.sclip[h - FD_NT][k].used; }
static void row_undo_keep(rowsnap *q, int when)        /* when 0: before the row goes, 1: after */
{
    int h;
    for (h = 0; h < FD_NT + 3; h++) {
        if (when)                                       /* (.. and whether the undo's row_chosen will mark the clip it leaves chosen as a clip) */
            q->usela[h] = *row_sel(h), q->umark[h] = h < FD_NT && !*row_used(h, q->usela[h] % FD_NC);
        else
            q->usel[h] = *row_sel(h), q->uused[h] = *row_used(h, q->k);
    }
}
static void row_redo_give(rowsnap *q, const uint8_t *still)
{
    int h;
    for (h = 0; h < FD_NT + 3; h++) {
        *row_used(h, q->k) = q->uused[h];
        if (still[h]) {
            const int was = q->usela[h] % FD_NC, at = was >= q->k ? was + 1 : was;     /* (where row_open moved the clip the undo left chosen) */
            if (q->umark[h] && at < FD_NC && at != q->usel[h])
                *row_used(h, at) = 0;                   /* (the mark the undo's row_chosen gave it, taken back) */
            *row_sel(h) = q->usel[h];
        }
    }
}
static void row_chosen(void)                            /* a track's chosen clip is always one of its clips, as a file read makes it */
{
    int t;
    for (t = 0; t < FD_NT; t++)
        if (!P.t[t].clip[P.t[t].clip_sel % FD_NC].used)
            P.t[t].clip[P.t[t].clip_sel % FD_NC].used = 1;
}
void u_row_drop(int rs)
{
    if (rs >= 0 && rs < NRSN)
        RSN[rs].used = 0;
}
void u_row_swap(int rs)                                 /* an undo or a redo of it: each turns it the other way */
{
    rowsnap *q;
    if (rs < 0 || rs >= NRSN || !RSN[rs].used)
        return;
    q = &RSN[rs];
    switch (q->op) {
    case 1: row_swap_in(q); break;
    case 2:
        if (q->used == 1)
            row_undo_keep(q, 0), row_close(q->k), row_src_put(q->sb), row_undo_keep(q, 1), q->used = 2;
        else {
            uint8_t still[FD_NT + 3];
            int h;
            for (h = 0; h < FD_NT + 3; h++)
                still[h] = *row_sel(h) == q->usela[h];
            row_open(q->k), row_src_put(q->sa), row_redo_give(q, still), q->used = 1;
        }
        break;
    case 3: {                                           /* a row's delete: undone, the chosen clips as before it where they are still as it left them; redone, as it left
                                                           them where they are still as the undo left them (as a row put in, F4 501: clip-fuzz's seed 416, 534) */
        uint8_t still[FD_NT + 3];
        int h;
        if (q->used == 1) {
            for (h = 0; h < FD_NT + 3; h++)
                still[h] = *row_sel(h) == q->usela[h];
            for (h = 0; h < FD_NT + 3; h++)             /* (row 16 goes off the end as the row comes back; a clip of it chosen since the delete was made one, empty: its mark
                                                           is no other step's, so the redo gives it back, 642) */
                q->ulast[h] = *row_used(h, FD_NC - 1);
            row_give(q), row_src_put(q->sb), q->used = 2;
            for (h = 0; h < FD_NT + 3; h++)
                if (still[h]) {
                    const int was = q->usela[h] % FD_NC, at = was >= q->k ? was + 1 : was;     /* (where row_open moved the slot the delete left chosen) */
                    if (q->umark[h] && at < FD_NC && at != q->usel[h])
                        *row_used(h, at) = 0;           /* (the mark the delete's row_chosen gave it, taken back) */
                    *row_sel(h) = q->usel[h];
                }
        } else {
            for (h = 0; h < FD_NT + 3; h++)
                still[h] = *row_sel(h) == q->usel[h];
            row_take(q), row_src_put(q->sa), q->used = 1;
            for (h = 0; h < FD_NT + 3; h++)
                *row_used(h, FD_NC - 1) |= q->ulast[h];
            for (h = 0; h < FD_NT + 3; h++)
                if (still[h])
                    *row_sel(h) = q->usela[h];
        }
        break;
    }
    }
    row_chosen();
    marks_forget();
}
static int row_slot(void)
{
    int i;
    for (i = 0; i < NRSN; i++)
        if (!RSN[i].used)
            return i;
    return -1;
}
/* An item, by a sixteenth it covers (docs/mockups/arranger/NOTES.md 4): moved, made longer or shorter, its left edge
 * moved keeping what is heard at every sixteenth, split, duplicated after itself, taken out. Each a step of undo */
static int arr_lay(const fd_cmd *k, fd_reply *r);
/* what the arranger's strip says of a step of undo (802): a clip by its name, as the arranger shows it (c_arr_name); several by how many */
static const char *note_of(int t, int c)
{
    static char b[24];
    const fd_clip *const k = &m_tclips(&P, t)[c < 0 ? 0 : c % FD_NCA];
    if (k->name[0]) snprintf(b, sizeof b, "%s", k->name);
    else if (c >= FD_NC) snprintf(b, sizeof b, "OWN CLIP");
    else snprintf(b, sizeof b, "CLIP %d", c + 1);
    return b;
}
static int arr_edit(int t, int pos, int op, int d, int to, fd_reply *r)
{
    fd_tline *k = m_tl(&P, t);                         /* (a strip's too, FD_NT + s: 515) */
    fd_clip *const cl = m_tclips(&P, t);
    const int i = m_arr_at(k, pos);
    static const char *const WHAT[8] = { "MOVE ITEM", "ITEM LENGTH", "ITEM START", "SPLIT ITEM", "DUPLICATE ITEM", "DELETE ITEM", "OWN CLIP", "LINK ITEM" };
    fd_arr a;
    int end, own = -1;
    if (i < 0)
        return refuse(r, "No item there");
    if (op == 8 && to == t)                             /* (to its own row: a move along it) */
        op = 0;
    if (op == 8) {                                      /* moved to track or strip `to`, from sixteenth d: laid there as ARR_LAY lays a clip of this track's (PASTE HERE), by its
                                                           rules and refusals, and taken off here; one step of undo for both (the design session's answer 3, 515) */
        const fd_arr it = k->arr[i];
        const fd_cmd lay = { FC_ARR_LAY, 0, 0, (int16_t)to, -1, -1, (int16_t)t, d, it.len, it.clip, (float)it.off };
        int got;
        if (to < 0 || to >= FD_NT + 3)
            return refuse(r, "No such track");
        u_group_begin(g_name ? g_name : "MOVE ITEM");
        got = arr_lay(&lay, r);
        if (got) {
            const int placed = r->result;
            u_push_arr("MOVE ITEM", t);
            u_note(note_of(t, it.clip), -1, 0, 0);
            m_arr_del(k, i);
            touch_arr(t);
            r->result = placed;
        }
        u_group_end();
        return got;
    }
    if (op < 0 || op > 7)
        return refuse(r, "No such change to an item");
    a = k->arr[i], end = (int)a.at + a.len;
    if ((op == 6 && a.clip >= FD_NC) || (op == 7 && a.clip < FD_NC))
        return refuse(r, op == 6 ? "That item plays a clip of its own already" : "That item plays its session clip already");
    if (op == 7 && (cl[a.clip].src >= FD_NC || !cl[cl[a.clip].src].used))     /* its session clip moved to another track, deleted or its row taken out (src 255: 500); or
                                                           its slot emptied, by a row pasted over it (clip-fuzz's seeds 427, 701: 519) */
        return refuse(r, "Its session clip is gone: there is nothing to link it to");
    if ((op == 2 && (d >= end || d < 0)) || (op == 3 && (d <= (int)a.at || d >= end)) || (op == 1 && d < 1) || (op == 0 && d < 0))
        return refuse(r, op == 3 ? "A split falls inside the item" : "The item would have no length");     /* (before its own clip is made: a refusal changes nothing, 515) */
    if (op != 5 && (op == 0 || op == 2 || op == 3 ? d : op == 4 ? end : (int)a.at) > FD_ARR_END)      /* where it, or its second piece, would begin: m_arr_lay lays nothing past the
                                                           timeline's end, and the item is taken off before it is laid again (813) */
        return refuse(r, "That does not fit on the timeline");
    if ((op == 3 && k->na >= FD_NARR) || (op == 4 && !m_arr_fits(k, end, a.len)))      /* one item more than a row holds: asked before its own clip is made and before anything is cut (813) */
        return refuse(r, "No room on the timeline: a track has 64 items");
    if (op == 6 || ((op == 3 || op == 4) && a.clip >= FD_NC)) {        /* a clip of its own: for the item, or for the second piece of an own one */
        if ((own = m_own_copy(k, cl, a.clip)) < 0)
            return refuse(r, "No room for another clip of its own: a track has 64");
        touch_clip(t, own);
    }
    u_push_arr(WHAT[op], t);
    u_note(note_of(t, a.clip), op == 3 ? d : -1, 0, 0);
    m_arr_del(k, i);
    switch (op) {
    case 0: m_arr_lay(k, d, a.len, a.clip, a.off); break;
    case 1: m_arr_lay(k, (int)a.at, d, a.clip, a.off); break;
    case 2: {                                           /* the clip stays counted from where the item began */
        const int64_t lt = q_loop_ticks(&cl[a.clip]);
        const int loop = (int)((lt + FD_STEP - 1) / FD_STEP);
        int off = (int)a.off + d - (int)a.at;
        if (off < 0 && loop > 0)
            off = ((off % loop) + loop) % loop;
        m_arr_lay(k, d, end - d, a.clip, off < 0 ? 0 : off);
        break;
    }
    case 3: m_arr_lay(k, (int)a.at, d - (int)a.at, a.clip, a.off), m_arr_lay(k, d, end - d, own >= 0 ? own : a.clip, a.off + d - (int)a.at); break;
    case 4: m_arr_lay(k, (int)a.at, a.len, a.clip, a.off), m_arr_lay(k, end, a.len, own >= 0 ? own : a.clip, a.off); break;
    case 6: m_arr_lay(k, (int)a.at, a.len, own, a.off); break;      /* made its own: a copy of its clip, its alone (docs/mockups/arranger/NOTES.md 1) */
    case 7: m_arr_lay(k, (int)a.at, a.len, cl[a.clip].src % FD_NC, a.off); break;      /* linked again: its own clip is let go */
    default: break;
    }

    r->result = op == 6 ? own : m_arr_at(k, op == 0 || op == 2 ? d : (int)a.at);       /* (made its own: the slot of its clip) */
    touch_arr(t);
    return 1;
}
/* ARR_LAY: clip d of track t, or of track (or strip) pad, laid on t's timeline. Another track's clip is laid as a clip of t's own, its notes and all; a
 * strip's onto another strip as one too, its locks carried onto the same kind of device as CLIP_PUT carries them; never between a track and a strip
 * (docs/ARRANGER-STRIPS-SPEC.md 2 and its answer 1, 515) */
/* clip `of`, number c of track `from`, made one of track t's timeline's own: its slot, or -1 with no room */
static int clip_own(const fd_clip *of, int from, int t, int c)
{
    static fd_clip src;                                 /* (a clip is large: not on apply's stack, which re-enters) */
    fd_clip *const cls = m_tclips(&P, t);
    const int cl = m_own_slot(m_tl(&P, t), cls);
    if (cl < 0)
        return -1;
    src = *of;
    u_own_keep(t, cl);
    if (SXT(t) || P.t[t].type == TY_AUDIO)              /* (a strip's: its locks carried onto the same kind of device, as CLIP_PUT's; an audio clip's, its sound with it: 604) */
        clip_into(&src, from, t, cl, 0, 0);
    else
        cls[cl] = src;
    cls[cl].used = 1;
    if (!cls[cl].name[0])                               /* (named by the clip it was made from, as before) */
        snprintf(cls[cl].name, sizeof cls[cl].name, "CLIP %d", (c < FD_NC ? c : src.src) + 1);
    cls[cl].src = 255;                                  /* made from no session clip of this row: LINK is refused (the design session's answer 6, 515) */
    touch_clip(t, cl);
    return cl;
}
/* a new clip of track (or strip) t's timeline's own named (613): the next CLIP n from 17 up that none of its other own clips is called; 1 to 16 read as the
 * session slots' own names */
void fd_own_name(int t, int cl)
{
    const fd_clip *const cls = m_tclips(&P, t);
    char nm[sizeof cls[0].name];
    int n, c, taken = 1;
    for (n = FD_NC + 1; taken && n < 1000; n++) {
        snprintf(nm, sizeof nm, "CLIP %d", n);
        for (taken = 0, c = FD_NC; c < FD_NCA && !taken; c++)
            taken = c != cl && cls[c].used && !strcmp(cls[c].name, nm);
        if (!taken)
            break;
    }
    snprintf(m_tclips(&P, t)[cl].name, sizeof cls[0].name, "%s", nm);
}
/* ARR_NEW (613): a new empty clip of the timeline's own laid on track (or strip) t, as long as what is laid up to a clip's 256 steps (an item longer
 * loops it); what it covers gives way, as under ARR_LAY. One step of undo. Result: its slot */
static int arr_new(const fd_cmd *k, fd_reply *r)
{
    const int t = k->t;
    fd_tline *const tl = m_tl(&P, t);
    fd_clip *const cls = m_tclips(&P, t);
    int cl, len;
    if (!SXT(t) && P.t[t].type == TY_AUDIO)
        return refuse(r, "An audio track's clips are recorded as sound");
    if (k->a < 0 || k->b < 1 || k->a > FD_ARR_END)
        return refuse(r, "No such place on the timeline, or no length");
    if (!m_arr_fits(tl, k->a, k->b > 999 * 16 ? 999 * 16 : k->b))      /* (as m_arr_lay cuts it) */
        return refuse(r, "No room on the timeline: a track has 64 items");
    if ((cl = m_own_slot(tl, cls)) < 0)
        return refuse(r, "No room for another clip of its own: a track has 64");
    u_push_arr(g_name ? g_name : "NEW CLIP", t);
    u_own_keep(t, cl);
    m_clip_init(&cls[cl]);
    len = k->b > FD_NS ? FD_NS : k->b;
    cls[cl].used = 1, cls[cl].src = 255;                /* (made from no session clip: LINK is refused, as an own copy of another track's clip) */
    cls[cl].len = (uint16_t)len, cls[cl].pages = (uint16_t)((len + 15) / 16);
    fd_own_name(t, cl);
    u_note(note_of(t, cl), -1, 0, 0);
    touch_clip(t, cl);
    m_arr_lay(tl, k->a, k->b, cl, 0);
    r->result = cl;                                     /* (touch_arr lets go the clips of its own of what it covered, their players with them) */
    touch_arr(t);
    return 1;
}
/* ADD BARS and CUT BARS on one row (ARR_BARS, 614): n sixteenths put in at sixteenth a (add), or taken out from a (cut), in timeline tl of row t. Its items
 * and its lanes' points after them move; an item across an edge is split there as ARR_EDIT 3 splits one, its second piece a clip of its own where it
 * had one (own: 0 counts those pieces in *own and makes none, for a try on a copy). Each lane keeps what it plays before and after, a point put at an
 * edge where that is wanted. 0: it does not fit (past the timeline's end, more items or points than a row holds) */
/* 1: with n sixteenths taken out of the middle of an item of that clip, what follows is what would have followed anyway: the cut is so many times round the clip's loop, and
 * nothing in it depends on which time round it is. Such an item is one again, shorter (803) */
static int cut_same(const fd_clip *c, int n)
{
    int i;
    if (!c->used || !c->len || (int64_t)n * FD_STEP % q_loop_ticks(c) || c->dir || c->tn)
        return 0;
    for (i = 0; i < c->nn; i++)
        if (c->n[i].cond && (c->n[i].cond < CD_FILL || c->n[i].cond >= CD_1ST))
            return 0;
    for (i = 0; i < FD_NS; i++)
        if (c->t[i].cond && (c->t[i].cond < CD_FILL || c->t[i].cond >= CD_1ST))
            return 0;
    for (i = 0; i < FD_NLANE; i++)
        if (c->lane[i].len || c->lane[i].speed || c->lane[i].dir)
            return 0;
    return 1;
}
static int bars_row(fd_tline *tl, int t, int a, int n, int add, int own, int *nown)
{
    static fd_arr out[FD_NARR + 8];
    const int b = a + n;
    int i, no = 0, l;
    for (i = 0; i < tl->na; i++) {
        const fd_arr it = tl->arr[i];
        const int at = (int)it.at, end = at + it.len;
        fd_arr x = it;
        if (no > FD_NARR)
            return 0;
        if (add) {
            if (at >= a) {
                if (at + n > FD_ARR_END)
                    return 0;
                x.at = (uint32_t)(at + n), out[no++] = x;
            } else if (end > a) {                       /* across the edge: split there, the second piece moved */
                int cl = it.clip;
                if (a + n > FD_ARR_END)
                    return 0;
                x.len = (uint16_t)(a - at), out[no++] = x;
                if (cl >= FD_NC) {
                    (*nown)++;
                    if (own && (cl = m_own_copy(tl, m_tclips(&P, t), cl)) < 0)
                        return 0;
                    if (own)                            /* (among what changed: touch_arr sees a slot already in use, 680) */
                        touch_clip(t, cl);
                }
                x.at = (uint32_t)(a + n), x.len = (uint16_t)(end - a), x.off = (uint16_t)(it.off + a - at > 65535 ? 65535 : it.off + a - at), x.clip = (uint8_t)cl;
                out[no++] = x;
            } else
                out[no++] = x;
        } else if (end <= a)
            out[no++] = x;
        else if (at >= b)
            x.at = (uint32_t)(at - n), out[no++] = x;
        else if (at < a && end > b && cut_same(&m_tclips(&P, t)[it.clip % FD_NCA], n))
            x.len = (uint16_t)(it.len - n), out[no++] = x;      /* across the whole cut, and it plays on as it would have: one, shorter (803) */
        else {                                          /* partly or wholly under the cut: what lies outside it stays, the right part joined up at a */
            int cl = it.clip;
            if (at < a)
                x.len = (uint16_t)(a - at), out[no++] = x;
            if (end > b) {
                if (at < a && cl >= FD_NC) {
                    (*nown)++;
                    if (own && (cl = m_own_copy(tl, m_tclips(&P, t), cl)) < 0)
                        return 0;
                    if (own)                            /* (among what changed: touch_arr sees a slot already in use, 680) */
                        touch_clip(t, cl);
                }
                x.at = (uint32_t)a, x.len = (uint16_t)(end - b), x.off = (uint16_t)(it.off + b - at > 65535 ? 65535 : it.off + b - at), x.clip = (uint8_t)cl;
                out[no++] = x;
            }
        }
    }
    for (i = 0; !add && i < no; i++) {                   /* two pieces of one that bars had been put into, side by side again: one (803) */
        int k;
        for (k = 0; (int)(out[i].at + out[i].len) == a && k < no; k++)
            if ((int)out[k].at == a && out[k].clip == out[i].clip && out[k].off == out[i].off + out[i].len && out[i].len + out[k].len <= 65535) {
                out[i].len = (uint16_t)(out[i].len + out[k].len);
                memmove(out + k, out + k + 1, sizeof out[0] * (size_t)(no - k - 1)), no--;
                break;
            }
    }
    if (no > FD_NARR)
        return 0;
    memcpy(tl->arr, out, sizeof out[0] * (size_t)no), tl->na = (uint8_t)no;
    for (l = 0; l < tl->nal; l++) {
        const int jump = tl->al[l].inst ? tl->al[l].jump : tl->al[l].param == MX_LMUTE;
        int any = 0, h1 = 0, h2 = 0, at0 = 0, atm = 0;
        float v1 = 0, v2;
        for (i = 0; i < tl->napt; i++)
            any |= tl->apt[i].lane == l && tl->apt[i].pos >= a;
        if (!any)
            continue;
        if (add) {
            v2 = m_apt_value(tl, l, (float)a, jump, &h2);
            for (i = 0; i < tl->napt; i++)
                if (tl->apt[i].lane == l && tl->apt[i].pos >= a) {
                    if (tl->apt[i].pos + n > 65535)
                        return 0;
                    tl->apt[i].pos = (uint16_t)(tl->apt[i].pos + n);
                }
            for (i = 0; i < tl->napt; i++)
                atm |= tl->apt[i].lane == l && tl->apt[i].pos == b;
            if (h2 && (!m_apt_set(tl, a, l, v2) || (!atm && !m_apt_set(tl, b, l, v2))))
                return 0;
            continue;
        }
        if (a > 0)
            v1 = m_apt_value(tl, l, (float)(a - 1), jump, &h1);
        v2 = m_apt_value(tl, l, (float)b, jump, &h2);
        m_apt_clear(tl, l, a, b);
        for (i = 0; i < tl->napt; i++)
            if (tl->apt[i].lane == l && tl->apt[i].pos >= b)
                tl->apt[i].pos = (uint16_t)(tl->apt[i].pos - n);
        for (i = 0; i < tl->napt; i++)
            if (tl->apt[i].lane == l)
                at0 |= tl->apt[i].pos == a, atm |= a > 0 && tl->apt[i].pos == a - 1;
        if ((h2 && !at0 && !m_apt_set(tl, a, l, v2)) || (a > 0 && h1 && !atm && !m_apt_set(tl, a - 1, l, v1)))
            return 0;
    }
    return 1;
}
/* Bars put in or taken out on the rows of `rows`, a bit each (ARR_BARS on every one, 614; ARR_GROUP 6 on those it lands on, 720): tried on copies, g_btry. need: how
 * many clips of its own each row's splits take. 0: refused, nothing changed */
static fd_tline g_btry[FD_NT + 3];
static int own_room(int h)                              /* how many more clips of its own row h's timeline can take */
{
    int c, room = 0;
    for (c = FD_NC; c < FD_NCA; c++)
        room += !m_tclips(&P, h)[c].used && !m_own_refs(m_tl(&P, h), c);
    return room;
}
static int bars_try(uint32_t rows, int a, int n, int add, int *need, fd_reply *r)
{
    int h;
    for (h = 0; h < FD_NT + 3; h++) {
        need[h] = 0;
        if (!(rows >> h & 1))
            continue;
        g_btry[h] = *m_tl(&P, h);
        if (!bars_row(&g_btry[h], h, a, n, add, 0, &need[h]))
            return refuse(r, "That does not fit on the timeline");
        if (need[h] > own_room(h))                      /* (each row's own pieces from its own row's slots) */
            return refuse(r, "No room for another clip of its own: a track has 64");
    }
    return 1;
}
/* .. which of those rows it changes */
static uint32_t bars_change(uint32_t rows)
{
    uint32_t m = 0;
    int h;
    for (h = 0; h < FD_NT + 3; h++) {
        const fd_tline *const tl = m_tl(&P, h), *const w = &g_btry[h];
        if (rows >> h & 1 && !(tl->na == w->na && !memcmp(tl->arr, w->arr, sizeof tl->arr[0] * tl->na) && tl->napt == w->napt && !memcmp(tl->apt, w->apt, sizeof tl->apt[0] * tl->napt)))
            m |= 1u << h;
    }
    return m;
}
/* .. and done, on the rows bars_change gave, their steps of undo kept already */
static void bars_do(uint32_t rows, int a, int n, int add)
{
    int h, dummy = 0;
    for (h = 0; h < FD_NT + 3; h++)
        if (rows >> h & 1)
            bars_row(m_tl(&P, h), h, a, n, add, 1, &dummy);
}
/* n sixteenths put in at sixteenth a, for the loop: one that begins there or later goes later, one across it grows, one that ends there or before stays; one that is
 * off stays off (720). 0: it would pass what a loop can be. go: done, not only asked */
static int bars_loop(int a, int n, int go)
{
    int la = (int)P.loop_a, ln = (int)P.loop_n;
    if (la >= a)
        la += n;
    else if (la + ln > a)
        ln += n;
    if (!ln && la > FD_ARR_END)
        la = FD_ARR_END;
    if (la > FD_ARR_END || ln > 999 * 16)               /* (as ARR_LOOP keeps them) */
        return 0;
    if (go && (la != (int)P.loop_a || ln != (int)P.loop_n))
        P.loop_a = (uint32_t)la, P.loop_n = (uint32_t)ln, touch_project();
    return 1;
}
/* .. and n sixteenths taken out from sixteenth a (803): what of it lies in them goes, one after them comes earlier; all of it in them: off. A playhead later on comes earlier with
 * what it stands on; one in them, to their place (arr_bars) */
static void bars_loop_cut(int a, int n)
{
    const int x0 = (int)P.loop_a, x1 = x0 + (int)P.loop_n, y0 = x0 <= a ? x0 : x0 >= a + n ? x0 - n : a, y1 = x1 <= a ? x1 : x1 >= a + n ? x1 - n : a;
    if (y0 == x0 && y1 == x1)
        return;
    P.loop_a = (uint32_t)y0, P.loop_n = (uint32_t)(y1 > y0 ? y1 - y0 : 0), touch_project();
}
/* sound being recorded onto the timeline as bars go in or out at sixteenth a, at the playhead or before it: it ends here, laid where it was, so that it goes with the rest (803) */
static int take_ends(int a)
{
    if (!rc_tl_on() || rc_get()->rn || a > Q.apos || !rc_cut())
        return 0;
    rec_land();
    return 1;
}
/* ARR_BARS (614): bars as long as the loop put in at its start (add), or d sixteenths of them at sixteenth b (720), or the loop's bars taken out (cut), or d from b (803), on every row,
 * tracks and strips. Tried first, so a refusal changes nothing; then one step of undo for every row it changes. Add by the loop leaves it where it is, over the new empty
 * bars; by a place, it goes along (bars_loop); cut turns it off (the Move keeps it as the last loop), and a playhead inside the cut goes to its place */
static int arr_bars(const fd_cmd *k, fd_reply *r)
{
    const int add = k->a == 0, here = k->d != 0, a = here ? k->b : (int)P.loop_a, n = here ? k->d : (int)P.loop_n;
    const uint32_t all = (1u << (FD_NT + 3)) - 1;
    int h, need[FD_NT + 3];
    const int at0 = Q.apos, la0 = (int)P.loop_a, ln0 = (int)P.loop_n;
    uint32_t ch;
    if (k->a < 0 || k->a > 1)
        return refuse(r, "No such change to the bars");
    if (!n)
        return refuse(r, "Set the loop over the bars first");
    if (a < 0 || a > FD_ARR_END || n < 1)
        return refuse(r, "No such place on the timeline, or no length");
    if (n > FD_ARR_END || (here && add && !bars_loop(a, n, 0)))
        return refuse(r, "That does not fit on the timeline");
    if (!bars_try(all, a, n, add, need, r) || (take_ends(a) && !bars_try(all, a, n, add, need, r)))
        return 0;
    ch = bars_change(all);
    u_group_begin(g_name ? g_name : add ? "ADD BARS" : "CUT BARS");
    for (h = 0; h < FD_NT + 3; h++)
        if (ch >> h & 1)
            u_push_arr(add ? "ADD BARS" : "CUT BARS", h);
    if (!ch)                                            /* (nothing from there on: a step of its own all the same, for the loop and the playhead, and so that undo takes back this and nothing older) */
        u_push_arr(add ? "ADD BARS" : "CUT BARS", 0);
    u_group_end();
    u_note(0, a, add ? n : -n, all);
    bars_do(ch, a, n, add);
    if (here && !add && Q.apos >= a + n)
        Q.apos -= n;                                    /* (the clock goes on: what it plays has only moved) */
    r->result = 0;
    for (h = 0; h < FD_NT + 3; h++)
        if (ch >> h & 1)
            touch_arr(h), r->result++;
    if (here && add)
        bars_loop(a, n, 1);
    if (!add) {
        if (here) bars_loop_cut(a, n);
        else P.loop_n = 0, touch_project();
        if (Q.apos >= a && Q.apos < a + n && !(here && at0 >= a + n))
            q_arr_seek16(a);
    }
    u_note_loop(la0, ln0, at0, here && !add);
    return 1;
}
/* bars put in or out, undone or redone (u_note_loop, 803): the loop as it was before (after) it, where it is still as the step left it; the playhead too while the clock stands. While
 * it runs, it goes on with what it plays where the step took it along (a cut by a place), wherever it has got to since; not out of a loop it plays round, nor under sound being
 * recorded where it is */
static void bars_loop_back(void)
{
    const int *const w = u_was_loop, la = (int)P.loop_a, ln = (int)P.loop_n, p = Q.apos, by = u_was_by;
    int to = p, a, n;
    if (la == w[0] && ln == w[1] && (la != w[3] || ln != w[4]))
        P.loop_a = (uint32_t)w[3], P.loop_n = (uint32_t)w[4], touch_project();
    if (!Q.playing) {
        if (p == w[2] && p != w[5])
            q_arr_seek16(w[5]);
        return;
    }
    if (u_was_looped != 2 || p < u_was_at || (rc_tl_on() && !rc_get()->rn))
        return;
    to = by > 0 || p >= u_was_at - by ? p + by : u_was_at;
    a = (int)P.loop_a, n = (int)P.loop_n;
    if (n && p >= a && p < a + n && (to < a || to >= a + n))
        return;
    if (to == p + by)
        Q.apos = to;                                    /* (the clock goes on: what it plays has only moved) */
    else
        q_arr_seek16(to);
}
/* the clip an item laid on track t plays when it is laid from clip c of track `from`: c itself where it is a session clip of t's; else a clip of t's timeline's
 * own, a copy. -1: no room for one */
static int item_clip(int from, int t, int c)
{
    int cl = c;
    if (from != t)                                      /* another track's: an own copy here, notes and all */
        return clip_own(&m_tclips(&P, from)[c], from, t, c);
    if (cl >= FD_NC && (cl = m_own_copy(m_tl(&P, t), m_tclips(&P, t), cl)) >= 0)
        touch_clip(t, cl);
    return cl;
}
static int arr_lay(const fd_cmd *k, fd_reply *r)
{
    const int t = k->t, sx = SXT(t);
    const int from = k->pad < 0 || k->pad >= FD_NT + 3 || k->pad == t ? t : (k->pad >= FD_NT) != sx ? -2 : k->pad;      /* pad: the track the clip is of (the owner, audit 183) */
    fd_tline *const tl = m_tl(&P, t);
    fd_clip *const cls = m_tclips(&P, t);
    int cl = k->d;
    if (from == -2)
        return refuse(r, "Clips paste between tracks, or between returns and master");
    if (k->d < 0 || k->d >= FD_NCA || k->b < 1 || k->a < 0 || !m_tclips(&P, from)[k->d].used)     /* (an empty session slot too: the design session's answer 5, 515) */
        return refuse(r, "No such clip, or no length");
    if (au_kind(from, t))
        return refuse(r, FD_AU_KIND);
    if (k->a > FD_ARR_END)
        return refuse(r, "That does not fit on the timeline");
    if (!m_arr_fits(tl, k->a, k->b > 999 * 16 ? 999 * 16 : k->b))      /* (as m_arr_lay cuts it. Asked here: m_arr_lay makes way first and finds the row full after, 813) */
        return refuse(r, "No room on the timeline: a track has 64 items");
    if (from != t && m_own_slot(tl, cls) < 0)
        return refuse(r, "No room for another clip of its own: a track has 64");
    if (from == t && cl >= FD_NC && m_own_slot(tl, cls) < 0)
        return refuse(r, "No room for another clip of its own: a track has 64");
    if (!au_ready(k, 0, 0, r))
        return 0;
    {
        const int one = g_nbr && !u_group_on();         /* (its sound's place and the timeline, one step; within ARR_EDIT's 8 that group is open already) */
        if (one)
            u_group_begin(g_name ? g_name : "LAY ITEM");
        au_bring();
        u_push_arr("LAY ITEM", t);
        if (one)
            u_group_end();
        u_note(note_of(from, k->d), -1, 0, 0);
    }
    cl = item_clip(from, t, cl);
    r->result = m_arr_lay(tl, k->a, k->b, cl, (int)k->v);
    touch_arr(t);
    return 1;
}
/* Several items at once (ARR_GROUP, docs/M0-AUDIT.md 584). Tried first on copies of the timelines' items, so a refusal changes nothing; then one step of undo
 * for every track it touches */
static int held_span(void)                              /* what is held, its first start to its last end, rounded up to whole bars, in sixteenths */
{
    int i, span = 0;
    for (i = 0; i < g_ahold.n; i++)
        span = (int)g_ahold.g[i].a.at + g_ahold.g[i].a.len - g_ahold.base > span ? (int)g_ahold.g[i].a.at + g_ahold.g[i].a.len - g_ahold.base : span;
    return (span + 15) / 16 * 16;
}
int fd_held_span(void) { return held_span(); }
int fd_held_item(int i, int *row, int *off, int *len, int *clip, const char **nm)      /* the i-th of what is held, for a picture of it laid (804). 0: no more */
{
    if (i < 0 || i >= g_ahold.n)
        return 0;
    *row = g_ahold.g[i].t, *off = (int)g_ahold.g[i].a.at - g_ahold.base, *len = g_ahold.g[i].a.len, *clip = g_ahold.g[i].clip;
    *nm = g_ahold.g[i].h >= 0 ? g_ahold.of[g_ahold.g[i].h].nm : "";
    return 1;
}
static int arr_group(const fd_cmd *k, const uint8_t *b, int nb, fd_reply *r)
{
    const uint8_t *const names = b;
    static arr_one g[AG_ROWS * FD_NARR];
    static int8_t hd[AG_HOLD];                          /* where a held clip's sound will be, if an undo moved it (640) */
    static fd_tline sim;
    static const char *const WHAT[7] = { "MOVE CLIPS", "COPY CLIPS", "DELETE CLIPS", "", "PASTE CLIPS", "", "PASTE CLIPS" };
    const int put = AG_PUT(k->a), room = k->a == 6, n = put ? g_ahold.n : nb / 5, lay = k->a < 2 || put, dr = lay ? k->d : 0;
    const int shape = k->a == 0 && k->pad == 1;         /* moved, the first named given a start and a length of its own: v and c (688) */
    fd_arr first = { 0 };                               /* .. as it will be laid */
    int64_t by;
    uint32_t rows = 0, to = 0, later = 0;                /* later: the rows room is made on (720) */
    int i, j, t, span = 0, split[AG_ROWS] = { 0 };
    if (k->a < 0 || k->a > 6 || (room && k->v != 0 && k->v != 1))
        return refuse(r, "No such change to items");
    if (k->a == 3 && !b && k->t >= 0 && k->t < AG_ROWS && k->c >= 0 && k->c < FD_NC) {      /* a session clip of row t held, as one item, once through at its own speed (804) */
        const fd_clip *const cl = &m_tclips(&P, k->t)[k->c];
        int64_t len;
        if (!cl->used)
            return refuse(r, "There is no clip there");
        len = ((int64_t)cl->len * q_step_ticks(cl, 0) + FD_STEP / 2) / FD_STEP;
        len = len < 1 ? 16 : len > 999 * 16 ? 999 * 16 : len;
        g_ahold.n = g_ahold.nc = 1, g_ahold.base = 0;
        g_ahold.g[0].t = (uint8_t)k->t, g_ahold.g[0].clip = (uint8_t)k->c, g_ahold.g[0].h = 0;
        g_ahold.g[0].a.at = 0, g_ahold.g[0].a.len = (uint16_t)len, g_ahold.g[0].a.off = 0, g_ahold.g[0].a.clip = (uint8_t)k->c;
        g_ahold.of[0].t = (uint8_t)k->t, g_ahold.of[0].c = (uint8_t)k->c, g_aholdc[0] = *cl;
        snprintf(g_ahold.of[0].nm, sizeof g_ahold.of[0].nm, "%.11s", note_of(k->t, k->c));
        cx_held_new(HS_GRP, 1);
        r->result = 1;
        return 1;
    }
    if (n < 1 || n > AG_ROWS * FD_NARR || (!put && !b))
        return refuse(r, put ? "No clips are copied" : "No items named");
    by = put ? (int64_t)k->b - g_ahold.base : k->b;
    if (put)
        memcpy(g, g_ahold.g, sizeof g[0] * (size_t)n);
    for (i = 0; i < n; i++, b += put ? 0 : 5) {
        int t2;
        if (!put) {
            const uint32_t pos = (uint32_t)b[1] | (uint32_t)b[2] << 8 | (uint32_t)b[3] << 16 | (uint32_t)b[4] << 24;
            const int it = (t = b[0]) < AG_ROWS ? m_arr_at(m_tl(&P, t), (int)pos) : -1;
            if (it < 0)
                return refuse(r, "No item there");
            g[i].t = (uint8_t)t, g[i].a = m_tl(&P, t)->arr[it], g[i].clip = g[i].a.clip, g[i].h = -1;
            for (j = 0; j < i; j++)
                if (g[j].t == t && g[j].a.at == g[i].a.at)
                    return refuse(r, "An item is named twice");
            if (k->a != 1)
                rows |= 1u << t;
        }
        if (!lay)
            continue;
        t = g[i].t, t2 = t + dr;
        if (t2 < 0 || t2 >= AG_ROWS || SXT(t2) != SXT(t))
            return refuse(r, "Clips move between tracks, or between returns and master");
        if (put ? !SXT(t) && (P.t[t2].type == TY_AUDIO) != (g_aholdc[g[i].h].au != 0) : au_kind(t, t2))
            return refuse(r, FD_AU_KIND);
        if (put && t2 != t && !SXT(t) && g_aholdc[g[i].h].au && P.t[t].type != TY_AUDIO)
            return refuse(r, FD_AU_FROM);
        if (g[i].a.at + by < 0 || g[i].a.at + by > FD_ARR_END)
            return refuse(r, "An item cannot start before bar 1, or past the timeline's end");
        if (shape && !i) {
            const int64_t loop = (q_loop_ticks(&m_tclips(&P, t)[g[0].clip]) + FD_STEP - 1) / FD_STEP;
            int64_t off;
            if (k->c < 1)
                return refuse(r, "The item would have no length");
            if (!(k->v >= 0) || k->v > FD_ARR_END)
                return refuse(r, "An item cannot start before bar 1, or past the timeline's end");
            if ((int)k->v + k->c > FD_ARR_END || k->c > 999 * 16)      /* (999 bars: the longest an item is) */
                return refuse(r, "That does not fit on the timeline");
            first = g[0].a, first.at = (uint32_t)k->v, first.len = (uint16_t)k->c;
            off = g[0].a.off + (int64_t)first.at - (g[0].a.at + by);      /* (what is heard at every sixteenth kept, as ARR_EDIT 2 keeps it) */
            if (off < 0 && loop > 0)
                off = (off % loop + loop) % loop;
            first.off = (uint16_t)(off < 0 ? 0 : off > 65535 ? 65535 : off);
        } else if (shape && t2 == g[0].t + dr && g[i].a.at + by < (int64_t)first.at + first.len && (int64_t)first.at < g[i].a.at + by + g[i].a.len)
            return refuse(r, "Those clips would lie over each other");
        to |= 1u << t2;
        if (put && t2 == t && g[i].clip < FD_NC && m_tclips(&P, t)[g[i].clip].used && !(m_clip_empty(&m_tclips(&P, t)[g[i].clip]) && g[i].h >= 0 && !m_clip_empty(&g_aholdc[g[i].h])))
            g[i].h = -1;                                /* (its session clip is there: played again, as a copied item's is. Not where it was deleted while chosen, which leaves its slot
                                                           a clip with nothing in it: the copy is laid, as for a slot that holds none, 726) */
    }
    if (k->a == 5) {                                    /* split at sixteenth d, each named item it lies inside, not on its edge, as ARR_EDIT op 3 splits one (608) */
        const int at = k->d;
        uint32_t cut = 0;
        int m = 0;
        for (t = 0; t < AG_ROWS; t++) {                 /* (room counted first: refused, nothing changes) */
            const fd_tline *const tl = m_tl(&P, t);
            const fd_clip *const cls = m_tclips(&P, t);
            int add = 0, need = 0, have = 0, c;
            for (i = 0; i < n; i++)
                if (g[i].t == t && at > (int)g[i].a.at && at < (int)g[i].a.at + g[i].a.len)
                    add++, need += g[i].a.clip >= FD_NC;
            if (!add)
                continue;
            if (tl->na + add > FD_NARR)
                return refuse(r, "No room on the timeline: a track has 64 items");
            for (c = FD_NC; c < FD_NCA; c++)
                have += !cls[c].used && !m_own_refs(tl, c);
            if (need > have)
                return refuse(r, "No room for more clips of their own: a track has 64");
            cut |= 1u << t, m += add;
        }
        if (!m)
            return refuse(r, "The playhead is not inside the chosen items");
        u_group_begin(g_name ? g_name : "SPLIT CLIPS");
        for (t = 0; t < AG_ROWS; t++)
            if (cut >> t & 1)
                u_push_arr("SPLIT CLIPS", t);
        u_group_end();
        u_note(0, at, 0, 0);
        for (i = 0; i < n; i++) {
            fd_tline *const tl = m_tl(&P, g[i].t);
            fd_clip *const cls = m_tclips(&P, g[i].t);
            const fd_arr a = g[i].a;
            const int end = (int)a.at + a.len;
            int own = -1;
            if (at <= (int)a.at || at >= end)
                continue;
            if (a.clip >= FD_NC && (own = m_own_copy(tl, cls, a.clip)) >= 0)      /* the second piece of an own one: a clip of its own, as ARR_EDIT's */
                touch_clip(g[i].t, own);
            m_arr_del(tl, m_arr_at(tl, (int)a.at));
            m_arr_lay(tl, (int)a.at, at - (int)a.at, a.clip, a.off), m_arr_lay(tl, at, end - at, own >= 0 ? own : a.clip, a.off + at - (int)a.at);
        }
        for (t = 0; t < AG_ROWS; t++)
            if (cut >> t & 1)
                touch_arr(t);
        r->result = m;
        return 1;
    }
    if (k->a == 3) {                                    /* held: each clip once */
        int nc = 0;
        for (i = 0; i < n; i++) {                       /* (counted first: refused, what was held before stays) */
            for (j = 0; j < i && !(g[j].t == g[i].t && g[j].clip == g[i].clip); j++)
                ;
            if (j == i && ++nc > AG_HOLD)
                return refuse(r, "That is more than 64 different clips: copy fewer at once");
        }
        nc = 0;
        g_ahold.n = 0, g_ahold.base = (int)g[0].a.at;
        for (i = 0; i < n; i++) {
            for (j = 0; j < nc && !(g_ahold.of[j].t == g[i].t && g_ahold.of[j].c == g[i].clip); j++)
                ;
            if (j == nc) {
                snprintf(g_ahold.of[nc].nm, sizeof g_ahold.of[nc].nm, "%.11s", note_of(g[i].t, g[i].clip));
                g_ahold.of[nc].t = g[i].t, g_ahold.of[nc].c = g[i].clip, g_aholdc[nc] = m_tclips(&P, g[i].t)[g[i].clip], nc++;
            }
            g[i].h = (int16_t)j;
            g_ahold.base = (int)g[i].a.at < g_ahold.base ? (int)g[i].a.at : g_ahold.base;
        }
        memcpy(g_ahold.g, g, sizeof g[0] * (size_t)n), g_ahold.n = n, g_ahold.nc = nc;
        cx_held_new(HS_GRP, nc);
        r->result = n;
        return 1;
    }
    if (room) {                                         /* first the rows later from there, by what is held rounded up to whole bars, as ARR_BARS does (720) */
        span = held_span();
        later = k->v == 1 ? (1u << AG_ROWS) - 1 : to;
        if (k->v == 1 && !bars_loop(k->b, span, 0))
            return refuse(r, "That does not fit on the timeline");
        if (!bars_try(later, k->b, span, 1, split, r) || (take_ends(k->b) && !bars_try(later, k->b, span, 1, split, r)))
            return 0;
    }
    for (t = 0; t < AG_ROWS && lay; t++) {              /* room for them all? */
        const fd_tline *const tl = room ? &g_btry[t] : m_tl(&P, t);
        int need = split[t];
        if (!(to >> t & 1))
            continue;
        memcpy(sim.arr, tl->arr, sizeof sim.arr), sim.na = tl->na;
        for (i = 0; i < n && k->a == 0; i++)
            if (g[i].t == t)
                m_arr_del(&sim, m_arr_at(&sim, (int)g[i].a.at));
        for (i = 0; i < n; i++)
            if (g[i].t + dr == t) {
                need += put ? g[i].h >= 0 : dr != 0 || (k->a == 1 && g[i].a.clip >= FD_NC);
                if ((shape && !i ? m_arr_lay(&sim, (int)first.at, first.len, first.clip, first.off) : m_arr_lay(&sim, (int)(g[i].a.at + by), g[i].a.len, g[i].a.clip, g[i].a.off)) < 0)
                    return refuse(r, "No room on the timeline: a track has 64 items");
            }
        if (need > own_room(t))
            return refuse(r, "No room for more clips of their own: a track has 64");
    }
    if (lay && !au_ready(k, names, nb, r))
        return 0;
    for (i = 0; put && i < g_ahold.nc; i++)
        hd[i] = (int8_t)cx_held_dest(HS_GRP + i, g_ahold.of[i].t + dr);
    if (room)
        rows = later = bars_change(later);
    u_group_begin(g_name ? g_name : WHAT[k->a]);
    au_bring();
    for (t = 0; t < AG_ROWS; t++)
        if ((rows | to) >> t & 1)
            u_push_arr(WHAT[k->a], t);
    u_group_end();
    {                                                   /* (what the strip says of it: one clip by its name, several by how many; what is laid, by where) */
        char on[24];
        if (n == 1) snprintf(on, sizeof on, "%s", note_of(g[0].t, g[0].clip));
        else snprintf(on, sizeof on, "%d CLIPS", n);
        u_note(put ? 0 : on, put ? k->b : -1, room ? span : 0, room ? (k->v == 1 ? (1u << AG_ROWS) - 1 : to) : 0);
    }
    if (room)
        bars_do(later, k->b, span, 1);
    if (put || k->a == 1 || (k->a == 0 && dr))          /* their clips first, while the items they come from still hold them */
        for (i = 0; i < n; i++) {
            const int h = g[i].h, c = h >= 0 ? clip_own(&g_aholdc[h], g[i].t, g[i].t + dr, g_ahold.of[h].c) : put ? g[i].clip : item_clip(g[i].t, g[i].t + dr, g[i].clip);
            if (c >= 0 && h >= 0 && hd[h] > 0)
                m_tclips(&P, g[i].t + dr)[c].au = (uint8_t)hd[h];
            if (c >= 0)
                g[i].clip = (uint8_t)c;
        }
    if (k->a == 0 || k->a == 2)
        for (i = 0; i < n; i++)
            m_arr_del(m_tl(&P, g[i].t), m_arr_at(m_tl(&P, g[i].t), (int)g[i].a.at));
    for (i = 0; i < n && lay; i++) {
        const fd_arr q = shape && !i ? first : g[i].a;
        m_arr_lay(m_tl(&P, g[i].t + dr), (int)(shape && !i ? first.at : g[i].a.at + by), q.len, g[i].clip, q.off);
    }
    for (t = 0; t < AG_ROWS; t++)
        if ((rows | to) >> t & 1)
            touch_arr(t);
    if (room && k->v == 1) {
        const int la0 = (int)P.loop_a, ln0 = (int)P.loop_n;
        bars_loop(k->b, span, 1);
        u_note_loop(la0, ln0, Q.apos, 0);
    }
    r->result = n;
    return 1;
}
/* A note's shape, and the track's for new ones (NOTE_SHAPE, SHAPE_DEF, docs/M0-AUDIT.md 809) */
static const char *shape_no(int t)
{
    return SXT(t) ? "Its steps play no notes" : P.t[t].type == TY_KIT ? "A kit's notes do not bend" : P.t[t].type == TY_AUDIO ? "An audio track has no notes" : 0;
}
/* a pressure set on a track where nothing hears one: a mapping of PRESSURE to its instrument's CUTOFF, or what it has in place of one, by 40 %.
 * It goes with the clip's step of undo; the track's own shape (c -1) has none, so there the mapping is one by itself.
 * Result: one more than the value it moves; 0: none was made */
static int press_map(int t, int c)
{
    fd_track *const k = &P.t[t];
    const int id = m_press_param(k);
    int at;
    if (id < 0 || g_unpress[t] == k->id_src || m_map_why(&P, t, k->id_src, id, ML_EXP, XS_PRESS) || (at = m_map_put(&P, t, k->id_src, id, ML_EXP, XS_PRESS)) < 0)
        return 0;
    k->map[at].a = 0.4f, k->map[at].flags &= (uint8_t)~MF_OFF;
    if (c >= 0)
        u_join_map(t, c, &k->map[at]);
    else
        u_push_map("PRESSURE", t, &k->map[at]);
    touch_track(t);
    return id + 1;
}
static int shape_cmd(const fd_cmd *k, fd_reply *r)
{
    const int t = k->t, def = k->op == FC_SHAPE_DEF, d = k->d, press = d == NB_PRESS0 || d == NB_PRESS1;
    fd_clip *const cl = def ? 0 : SXCL(t, k->c);
    float v[NB_N] = { 0 };
    int i, n = 0;
    if (shape_no(t))
        return refuse(r, shape_no(t));
    for (i = 0; !def && i < cl->nn; i++)
        n += cl->n[i].step == k->a && (k->b == -1 || cl->n[i].pitch == k->b);
    if (!def && !n)
        return refuse(r, "No such note");
    if (d < -1 || d >= NB_N)
        return refuse(r, "No such value of a note's shape");
    if (d >= 0 && !(k->v == k->v))
        return refuse(r, "That is not a number");
    if (!def) {
        const char *const what = press ? "PRESSURE" : "BEND";
        if (!g_name)
            g_name = what;
        edit(k, t, k->c);
        if ((k->flags & FD_CF_CONT) && u_newest_clip(t, k->c) && u_newest_is("EDIT", t))     /* (a gesture begun by a mark that named nothing) */
            u_rename(what, t, k->c);
    }
    for (i = 0; !def && i < cl->nn; i++)
        if (cl->n[i].step == k->a && (k->b == -1 || cl->n[i].pitch == k->b)) {
            const fd_shape s = (m_shape_set(&cl->n[i], d, k->v), m_shape_of(&cl->n[i]));
            m_sh_read(&s, v);
        }
    if (def)
        m_sh_set(&P.t[t].defshape, d, k->v), m_sh_read(&P.t[t].defshape, v), touch_track(t);
    r->result = press && v[d] > 0 && m_press_heard(&P.t[t]) == PH_NOT_MAPPED ? press_map(t, def ? -1 : k->c) : 0;
    return 1;
}
/* Several notes of a clip at once (NOTE_GROUP, docs/M0-AUDIT.md 585) */
static int note_group(const fd_cmd *k, const uint8_t *b, int nb, fd_reply *r)
{
    static fd_note g[FD_NN], at[FD_NN];                 /* as they are, and as they will be */
    static fd_trig was[FD_NS];
    static uint8_t in[FD_NN], left[FD_NS];              /* named; the notes a step keeps */
    fd_clip *const cl = &P.t[k->t].clip[k->c];
    const int put = k->a == 3 || k->a == 4, each = k->a == 4 ? 9 + FD_SHBYTES : 9, n = nb / (put ? each : 3);      /* (4: as 3, with each note's shape, 809) */
    int i, j;
    if (!b || n < 1 || n > FD_NN || k->a < 0 || k->a > 4)
        return refuse(r, "No notes named");
    if (k->b < -FD_NS * FD_SUB || k->b > FD_NS * FD_SUB)
        return refuse(r, "No such step");
    memset(in, 0, sizeof in), memset(left, 0, sizeof left);
    for (i = 0; i < n && put; i++, b += each) {            /* put in: each whole, as it was copied; one of its pitch on its step gives way (named, as it were) */
        const int len = b[4] | b[5] << 8, mi = (int8_t)b[1];
        if (b[2] > 127 || b[3] < 1 || b[3] > 127 || mi < -(FD_SUB - 1) || mi > FD_SUB - 1 || len < 1 || len > FD_NS * FD_SUB || b[6] > 100)
            return refuse(r, "No such note");
        memset(&at[i], 0, sizeof at[i]);
        at[i].step = b[0], at[i].micro = (int8_t)mi, at[i].pitch = b[2], at[i].vel = b[3], at[i].len = (uint16_t)len, at[i].nch = b[6] > 99 ? 99 : b[6], at[i].cond = b[7] < FD_NCOND ? b[7] : 0, at[i].nrt = b[8] > 7 ? 7 : b[8];
        if (each > 9 && !shape_no(k->t)) {              /* (a kit's and an audio track's stay plain) */
            fd_shape sh;
            m_sh_from(&sh, b + 9), m_shape_give(&at[i], &sh);
        }
        g[i] = at[i];
        for (j = 0; j < cl->nn; j++)
            in[j] |= cl->n[j].step == b[0] && cl->n[j].pitch == b[2];
    }
    for (i = 0; i < n && !put; i++, b += 3) {
        for (j = 0; j < cl->nn && !(cl->n[j].step == b[0] && cl->n[j].pitch == b[1]); j++)
            ;
        if (j == cl->nn)
            return refuse(r, "No such note");
        if (in[j])
            return refuse(r, "A note is named twice");
        in[j] = 1, g[i] = at[i] = cl->n[j];
        if (k->a == 2)
            continue;
        if (b[2] > 127)
            return refuse(r, "No such step or pitch");
        if (k->b % FD_SUB == 0) {                       /* by whole steps: its nudge is kept as it is */
            const int s = g[i].step + k->b / FD_SUB;
            if (s < 0 || s >= FD_NS)
                return refuse(r, "A note would fall outside the clip");
            at[i].step = (uint8_t)s;
        } else {
            const int pos = g[i].step * FD_SUB + g[i].micro + k->b, s = (pos + 6) / FD_SUB;
            if (pos < -6 || s >= FD_NS)
                return refuse(r, "A note would fall outside the clip");
            at[i].step = (uint8_t)s, at[i].micro = (int8_t)(pos - s * FD_SUB);
        }
        at[i].pitch = b[2];
    }
    for (j = 0; j < cl->nn; j++)
        if (!in[j] || k->a == 1)
            left[cl->n[j].step]++;
    if (k->a != 2) {
        static uint8_t full[FD_NS];
        if ((k->a == 1 || put) && cl->nn + n > FD_NN)
            return refuse(r, "The clip holds all the notes it can");
        memcpy(full, left, sizeof full);
        for (i = 0; i < n; i++) {
            for (j = 0; j < cl->nn; j++)
                if ((!in[j] || k->a == 1) && cl->n[j].step == at[i].step && cl->n[j].pitch == at[i].pitch)
                    return refuse(r, "A note of that pitch is on that step already");
            for (j = 0; j < i; j++)
                if (at[j].step == at[i].step && at[j].pitch == at[i].pitch)
                    return refuse(r, "Two of them would be the same note");
            if (++full[at[i].step] > FD_CHORD)
                return refuse(r, "That step holds all the notes it can");
        }
    }
    edit(k, k->t, k->c);
    memcpy(was, cl->t, sizeof was);
    if (k->a != 1)
        for (i = 0; i < n; i++)
            for (j = cl->nn - 1; j >= 0; j--)
                if (cl->n[j].step == g[i].step && cl->n[j].pitch == g[i].pitch) {
                    m_note_del(cl, j);
                    break;
                }
    for (i = 0; i < n && k->a != 2; i++) {
        if (at[i].step != g[i].step && !left[at[i].step] && !m_step_notes(cl, at[i].step, 0) && !m_step_locks(cl, at[i].step))
            cl->t[at[i].step] = was[g[i].step];         /* the step's own values go with the notes to a step that had nothing */
        if (put && !m_step_notes(cl, at[i].step, 0) && !m_step_locks(cl, at[i].step)) {      /* put in on a step with nothing on it: the track's own values first, as a note put in alone (595) */
            fd_trig *const q = &cl->t[at[i].step], w = *q;
            fd_trig fresh;
            m_trig_default(&fresh);
            if (w.chance == fresh.chance && w.cond == fresh.cond && w.ratch == fresh.ratch && w.func == fresh.func && w.amt == fresh.amt && w.flags == fresh.flags)
                *q = P.t[k->t].deftrig, q->gvel = w.gvel, q->gmicro = w.gmicro, q->glen = w.glen;
        }
        cl->n[cl->nn++] = at[i];
    }
    if (k->a != 2)
        cl->used = 1;                                   /* (a slot that was no clip is one now: without it the notes were played and not saved, 595) */
    r->result = n;
    return 1;
}
/* Clip cl of an audio track plays the sound in a place, n16 sixteenths long at the project's tempo (565): from its sixteenth `from`, over len
 * steps, at its own speed */
static void au_give(fd_clip *cl, int place, double n16, int from, int len)
{
    const double e = (from + len) / n16;
    m_au_fresh(cl);                                     /* (a new clip: LOOP as a new player's, its own; one that had a sound keeps its values) */
    cl->au = (uint8_t)(place + 1), cl->used = 1;
    cl->as = (float)(from / n16), cl->ae = (float)(fabs(e - 1) * n16 < 0.001 ? 1 : e > FD_AE_MAX ? FD_AE_MAX : e);
    cl->speed = 5;                                      /* (a step a sixteenth) */
    cl->len = (uint16_t)len;
    m_clip_bound(cl);
}
/* AUDIO_CLIP 3 (docs/M0-AUDIT.md 590): where the stretch starts, where it ends and how many steps it lasts, at once. An item that was as long as its own clip stays so */
static int audio_trim(const fd_cmd *k, fd_reply *r)
{
    static const float R[FD_NSPEED] = { 16, 8, 4, 2, 4.0f / 3, 1, 2.0f / 3, 0.5f };      /* sixteenths a step, by the clip's speed */
    const int t = k->t, c = k->c;
    fd_clip *const cl = &P.t[t].clip[c];
    fd_tline *const tl = m_tl(&P, t);
    const float as = k->v, ae = (float)((double)k->b / 16777216.0);
    const int was16 = (int)lroundf(cl->len * R[cl->speed & 7]);
    int i, j, now16;
    if (!cl->au)
        return refuse(r, "That clip holds no sound");
    if (!(as >= 0 && as < 1) || !(ae > as + 1e-5f) || ae > FD_AE_MAX || k->d < 1 || k->d > FD_NS)
        return refuse(r, "No such stretch of the sound");
    now16 = (int)lroundf(k->d * R[cl->speed & 7]);
    if (!(k->flags & FD_CF_CONT) && c >= FD_NC) {       /* its items with it, one step of undo for both */
        u_group_begin(g_name ? g_name : "TRIM");
        u_push_arr("TRIM", t);
        u_push("TRIM", t, c);
        u_group_end();
        touch_clip(t, c);
    } else
        edit(k, t, c);
    cl->as = as, cl->ae = ae, cl->len = (uint16_t)k->d;
    m_clip_bound(cl);
    for (i = 0; i < tl->na && c >= FD_NC && now16 >= 1 && now16 != was16; i++) {
        int n = now16;
        if (tl->arr[i].clip != c || tl->arr[i].off || tl->arr[i].len != was16)
            continue;
        for (j = 0; j < tl->na; j++)                    /* (never over the next one) */
            if (tl->arr[j].at > tl->arr[i].at && (int)(tl->arr[j].at - tl->arr[i].at) < n)
                n = (int)(tl->arr[j].at - tl->arr[i].at);
        tl->arr[i].len = (uint16_t)n;
        touch_arr(t);
    }
    return 1;
}
static int audio_lay(const fd_cmd *k, fd_reply *r)
{
    const int t = k->t, c = k->c, place = k->b;
    fd_tline *const tl = m_tl(&P, t);
    fd_clip *const cls = m_tclips(&P, t);
    double n16;
    int steps, i, n, room = 0;
    if (SXT(t) || P.t[t].type != TY_AUDIO)
        return refuse(r, "Only an audio track's clips hold sound");
    if (place < 0 || place >= 16 || P.t[t].slot[place].src != SRC_SAMPLE || (!P.t[t].slot[place].path[0] && d_sample_secs(t, place) <= 0))
        return refuse(r, "That place holds no sound");
    if (c >= FD_NCA || (c >= FD_NC && !cls[c].used) || (c < 0 && (k->a < 0 || k->a > FD_ARR_END)))
        return refuse(r, "No such clip, or no such place on the timeline");
    n16 = d_sample_secs(t, place) * (double)P.bpm / 15;
    if (n16 <= 0 || fd_host_slot_waiting(t, place)) {   /* the host reads a file after the command that names it: till then the place holds nothing, or what it held */
        r->result = 0;
        return 1;
    }
    if (d_slot_missing(t, place))
        return refuse(r, "That sound could not be found or read");
    if (fabs(n16 - floor(n16 + 0.5)) < 0.02 && n16 > 0.5)     /* a loop cut to its steps, but for a few frames: those steps */
        n16 = floor(n16 + 0.5);
    steps = (int)ceil(n16 - 1e-6);
    steps = steps < 1 ? 1 : steps;
    if (c >= 0) {                                       /* into a clip: one step with the sound put in its place, as AUDIO_CLIP's */
        const int ps = u_last_place(t);
        if (ps >= 0 && ps < NPSN && PSN[ps].used == 2 && PSN[ps].t == t && PSN[ps].pad == place && u_join_clip(c, g_name ? g_name : "CLIP SOUND"))
            touch_clip(t, c);
        else
            edit(k, t, c);
        au_give(&cls[c], place, n16, 0, steps > FD_NS ? FD_NS : steps);
        r->result = 1;
        return 1;
    }
    n = (steps + FD_NS - 1) / FD_NS;
    for (i = FD_NC; i < FD_NCA; i++)
        room += !cls[i].used && !m_own_refs(tl, i);
    if (room < n || tl->na + n > FD_NARR)
        return refuse(r, "No room on the timeline: a track has 64 items");
    u_push_arr_on(g_name ? g_name : "LAY SOUND", t);
    if (k->d == 1)                                      /* (a render onto an audio track made for it: one step with that too, 724) */
        u_join_type(t, g_name ? g_name : "LAY SOUND");
    for (i = 0; i < n; i++) {
        const int cl = m_own_slot(tl, cls), from = i * FD_NS, len = steps - from > FD_NS ? FD_NS : steps - from;
        u_own_keep(t, cl);
        m_clip_init(&cls[cl]);
        snprintf(cls[cl].name, sizeof cls[cl].name, "%.11s", d_sample_name(t, place));
        cls[cl].src = 255;                              /* made from no session clip: LINK is refused, as another track's copy's is */
        au_give(&cls[cl], place, n16, from, len);
        m_arr_lay(tl, k->a + from, len, cl, 0);
        touch_clip(t, cl);
    }
    touch_arr(t);
    r->result = n;
    return 1;
}
static int scene_op(const fd_cmd *cmd, fd_reply *r)
{
    const int k = cmd->a, op = cmd->b;
    rowsnap *q;
    int t, rs, au;
    if (k < 0 || k >= FD_NC || op < 0 || op > 3)
        return refuse(r, "No such scene");
    if (op == 0) {                                      /* COPY */
        for (t = 0; t < FD_NT; t++)
            g_rowcb.clip[t] = P.t[t].clip[k];
        for (t = 0; t < 3; t++)                         /* (292) */
            g_rowcb.sclip[t] = P.sclip[t][k];
        memcpy(g_rowcb.name, P.scene[k], sizeof g_rowcb.name);
        g_rowcb.has = 1;
        cx_held_new(HS_ROW, FD_NT);
        return 1;
    }
    if (op == 1 && !g_rowcb.has)
        return refuse(r, "No scene is copied yet");
    if (op == 2 && (k == FD_NC - 1 || row_holds(FD_NC - 1)))
        return refuse(r, "Scene 16 is not empty: there is no room to put a scene in");
    if (op == 1 && !au_ready(cmd, 0, 0, r))             /* (its sounds, where an undo has moved them: 640) */
        return 0;
    if ((rs = row_slot()) < 0)
        return refuse(r, "No room to keep it for undo");
    q = &RSN[rs];
    q->used = 1, q->op = op, q->k = op == 2 ? k + 1 : k, q->ni = 0;
    if (op == 1) {                                      /* PASTE OVER IT: the copied row and this one change places; undo changes them back */
        for (t = 0; t < FD_NT; t++)
            q->clip[t] = g_rowcb.clip[t], au = cx_held_dest(HS_ROW + t, t), q->clip[t].au = (uint8_t)(au > 0 ? au : q->clip[t].au);
        for (t = 0; t < 3; t++)                         /* (292) */
            q->sclip[t] = g_rowcb.sclip[t];
        memcpy(q->name, g_rowcb.name, sizeof q->name);
        u_group_begin("PASTE SCENE");                   /* (what it brings and the row, one step) */
        au_bring();
        row_swap_in(q);
        for (t = 0; t < FD_NT + 3; t++)                 /* a slot the paste left empty that items play stays a clip, empty: they play an empty clip (F1, 500; a strip's too, 515) */
            if (!m_tclips(&P, t)[k].used) {
                const fd_tline *tl = m_tl(&P, t);
                int i;
                for (i = 0; i < tl->na; i++)
                    if (tl->arr[i].clip == k)
                        m_tclips(&P, t)[k].used = 1, i = tl->na;
            }
    } else {
        row_src_take(q->sb);
        if (op == 2)
            row_open(q->k);
        else {
            row_rec_end(q->k);                          /* (a recording into the row ends first, as row_take ends it: the chosen clips it gives back are the ones before) */
            for (t = 0; t < FD_NT + 3; t++)             /* (the chosen clips before the delete, for its undo: 534) */
                q->usel[t] = *row_sel(t);
            row_take(q);
            for (t = 0; t < FD_NT + 3; t++)             /* (.. and as it leaves them, and whether its row_chosen marks the one it leaves chosen) */
                q->usela[t] = *row_sel(t), q->umark[t] = t < FD_NT && !*row_used(t, q->usela[t] % FD_NC);
        }
        row_src_take(q->sa);
    }
    u_push_row(op == 1 ? "PASTE SCENE" : op == 2 ? "INSERT SCENE" : "DELETE SCENE", rs);
    if (op == 1)
        u_group_end();
    row_chosen();
    marks_forget();
    touch_all();
    return 1;
}
static int apply(const fd_cmd *k, const void *blob, int nblob, fd_reply *r)
{
    const int t = k->t, c = k->c;
    int i;
    {
        const int rb = rec_busy(k);
        if (rb == 1)
            return refuse_code(r, FD_E_REC_BUSY, REC_BUSY);
        if (rb == 2)
            return 1;
    }
    switch (k->op) {
    case FC_NOP:
        break;

    /* ---------------------------------------------------------------- what plays */
    case FC_PLAY:                                       /* Play picks up the clips that were playing when it stopped, and no others: a track that was silent stays silent */
        if (k->a == 2 && rc_cut())
            rec_land();
        if (k->a == 2)
            q_from_top();
        else
            q_play(k->a != 0);
        break;
    case FC_LAUNCH: {
        int cc = c < 0 ? -1 : c, when;
        if (c >= FD_NC)
            return refuse(r, "No such clip");
        if (!(k->a & 4))                                /* a launch or a stop takes the track to its session (pure Live: answer 10, 517); only choosing does not */
            session(t);
        if (!SXT(t) && cc >= 0 && cc == q_rec_clip(t)) {
            /* the clip being recorded into: a launch, a press or a release of it is a plain launch, whatever its MODE, which never stops it: it is
             * chosen, and a wait on its track withdrawn (q_launch_at); its playhead goes on (B1, 392, 396) */
            if (P.t[t].clip_sel != cc)
                P.t[t].clip_sel = (uint8_t)cc, touch_track(t);
            if (!(k->a & 4))
                q_launch_at(t, cc, k->a & 1 ? LAT_ONCE : q_when(t, cc));     /* (when: for one not begun whose wait another launch took, 552) */
            break;
        }
        if (k->a & 24) {                                /* a press or a release of the clip: its MODE says what it does (docs/mockups/session/NOTES.md 2) */
            const fd_play *p = SXT(t) ? &Q.sx[t - FD_NT] : &Q.tr[t];     /* (a strip's, 274) */
            const int mode = cc >= 0 ? SXCL(t, cc)->mode : CM_TRIGGER, has = cc >= 0 && (p->clip == cc || p->queued == cc);
            if (cc < 0 || (k->a & 4))
                ;
            else if (k->a & 16) {                       /* a release: only a GATE's stops it, at the clip's own LAUNCH AT */
                if (mode != CM_GATE || !has || !Q.playing)
                    break;
                q_launch_at(t, -1, k->a & 1 ? LAT_ONCE : q_when(t, cc));
                break;
            } else if (mode == CM_TOGGLE && p->clip == cc && p->queued == -1 && Q.playing) {
                q_launch_at(t, -1, k->a & 1 ? LAT_ONCE : q_when(t, cc));
                break;
            }
        }
        when = k->a & 1 ? LAT_ONCE : q_when(t, cc);
        if (k->a & 6) {                                 /* the clock left as it is, or the clip only chosen: nothing is made a clip by it */
            if (cc >= 0 && SXT(t) && P.ssel[t - FD_NT] != cc)
                P.ssel[t - FD_NT] = (uint8_t)cc, touch_project();
            else if (cc >= 0 && !SXT(t) && P.t[t].clip_sel != cc)
                P.t[t].clip_sel = (uint8_t)cc, touch_track(t);
            if (!(k->a & 4))
                q_launch_at(t, cc, when);
            break;
        }
        launch_at(t, cc, when);
        break;
    }
    case FC_SCENE:                                      /* a row starts on one tick: the project's LAUNCH AT, whatever its clips' own */
        if (k->a < 0 || k->a >= FD_NC)
            return refuse(r, "No such scene");
        for (i = 0; i < FD_NT + 3; i++)                 /* every track and strip to its session (517) */
            session(i);
        for (i = 0; i < FD_NT; i++)
            launch_at(i, q_rec_clip(i) == k->a || (P.t[i].clip[k->a].used && !m_clip_empty(&P.t[i].clip[k->a])) ? k->a : -1, P.launch % LAT_N);     /* (a slot
                                                           being recorded into is a clip of its row: launched as a launch of it is, B1, 392, 396) */
        for (i = 0; i < 3; i++)                         /* the strips' clips in that row too, with the tracks' (230) */
            q_slaunch(i, P.sclip[i][k->a].used && !m_clip_empty(&P.sclip[i][k->a]) ? k->a : -1, P.launch % LAT_N);
        break;
    case FC_STOP_ALL:
        for (i = 0; i < FD_NT + 3; i++)                 /* a stop of every one: to its session, as a stop (answer 10, 517) */
            session(i);
        for (i = 0; i < FD_NT; i++)
            q_launch_at(i, -1, P.launch % LAT_N);
        for (i = 0; i < 3; i++)                         /* and the strips' clips (230) */
            q_slaunch(i, -1, P.launch % LAT_N);
        break;
    case FC_LAUNCH_AT:
        if (k->a < 0 || k->a >= LAT_N)
            return refuse(r, "LAUNCH AT is at once, the next beat or the next bar");
        if (P.launch != k->a) {
            u_push_launch("LAUNCH AT");
            P.launch = (uint8_t)k->a;
            touch_project();
        }
        break;
    case FC_CLIP_LAUNCH: {
        fd_clip *cl = SXCL(t, c);                       /* (a strip's too, 274) */
        static const int TOP[4] = { CM_N - 1, CL_N - 1, CF_N - 1, 64 };
        if (k->a < 0 || k->a > 3 || k->b < (k->a == 3 ? 1 : 0) || k->b > TOP[k->a])
            return refuse(r, "No such launch setting");
        edit(k, t, c);
        if (k->a == 0) cl->mode = (uint8_t)k->b;
        else if (k->a == 1) cl->lat = (uint8_t)k->b;
        else if (k->a == 2) cl->fol = (uint8_t)k->b;
        else cl->after = (uint8_t)k->b;
        break;
    }
    case FC_SCENE_OP:
        return scene_op(k, r);
    case FC_MIDI_IN: {                                  /* a note from outside: to whichever tracks hear it. Named by the device it came from; none: the Move's own socket */
        char src[FD_MIDI_DEV];
        if (blob && nblob > 0)
            name_from(src, sizeof src, blob, nblob);
        else
            strcpy(src, FD_MIDI_MOVE);
        q_midi_in(t, k->a, k->b, k->d, src);
        break;
    }
    case FC_PAD:
        if (k->d > 0 && k->b > 0 && P.t[t].type == TY_SYNTH && P.t[t].engine == EN_STRUM)
            st_pick_at(t, k->d);                        /* (a string clicked on the page: picked where it was clicked) */
        if (k->d > 0 && k->b > 0 && P.t[t].type == TY_SYNTH && P.t[t].engine == EN_BRACKISH)
            bk_place_at(t, k->d);                       /* (.. and a tank: struck where it was clicked) */
        q_pad(t, k->a, k->b);
        if (Q.rec && Q.playing && Q.tr[t].clip >= 0)    /* it was written into the playing clip */
            touch_clip(t, Q.tr[t].clip);
        break;
    case FC_LOCK_REC_END:
        rl_end();
        break;
    case FC_RECORD:
        if (k->a == 2) {                                /* ends at the coming bar line, timed here (docs/PAGE-CLIPS-SPEC.md 3, docs/M0-AUDIT.md 365) */
            if (Q.rec && Q.playing)
                q_rec_end(1);
            else if (Q.rec) {                           /* the clock stopped: Record ends at once, and a count-in is called off (384) */
                if (q_count_on())                       /* (its end reached, the clock not yet started, too: G, 392) */
                    q_play(0);
                rl_end(), q_rec_end(0);
                Q.rec = 0;
            }
            break;
        }
        if (!k->a)
            rl_end(), q_rec_end(0);
        else if (!Q.rec)
            q_rec_pass();
        Q.rec = k->a != 0;
        break;
    case FC_REC_CLIP: {                                 /* the page's record button on an empty slot (docs/PAGE-CLIPS-SPEC.md 3, docs/M0-AUDIT.md 365) */
        fd_clip *cl;
        int sel0, was, wq, used0;
        if (SXT(t))
            return refuse(r, "A return's clips hold locks: nothing is recorded into them");
        if (c >= FD_NC)                                 /* (an own clip, 16 and up, is the timeline's: 384) */
            return refuse(r, "A new clip is recorded into a slot of the session");
        cl = &P.t[t].clip[c];
        if (P.t[t].type == TY_AUDIO)
            return refuse(r, "An audio track's clips are recorded as sound");
        if (P.t[t].seq == SQ_TUMBLE)
            return refuse(r, "TUMBLE has no steps to record into");
        if (!clip_blank(cl))                            /* (a used clip with nothing in it but its name, length or launch settings is a clip too: 384) */
            return refuse(r, "That slot holds a clip: a new one is recorded into an empty slot");
        if (q_rec_ending())                             /* (a RECORD 2 end waits: 384) */
            return refuse(r, "A recording is ending at the bar");
        rec_end_on(k);                                  /* a second on the same track: the first ends at once, cut to its bars; Record stays on (383, 497) */
        if (q_rtl_track() == t)                         /* (notes onto its timeline: ended where they got to, 616) */
            q_rtl_end();
        sel0 = P.t[t].clip_sel, was = Q.tr[t].clip, wq = Q.tr[t].queued, used0 = cl->used;
        u_push(g_name ? g_name : "EDIT", t, c), g_markh[t][c] = clip_hash(cl);     /* always a step of its own, even where the slot is as it was last kept (385) */
        u_mark_rec(sel0);                               /* (its undo stops what plays the slot and gives back the chosen clip: 395) */
        touch_clip(t, c);
        m_clip_init(cl);
        cl->used = 1;
        snprintf(cl->name, sizeof cl->name, "CLIP %d", c + 1);
        session(t);                                     /* (a launch of its slot: to its session, 517) */
        launch_at(t, c, q_when(t, c));                  /* (its own launch, before it records: a launch of it while it records does nothing, B1, 392) */
        q_rec_new(t, c, sel0, was, wq, used0);
        if (!Q.rec)
            q_rec_pass();
        Q.rec = 1;
        break;
    }
    case FC_REC_TL:                                     /* notes recorded onto the timeline where it is empty (the arranger on the Move, engine work 1: 616) */
        if (SXT(t))
            return refuse(r, "A return's clips hold locks: nothing is recorded into them");
        if (P.t[t].type == TY_AUDIO)
            return refuse(r, "An audio track's clips are recorded as sound");
        if (P.t[t].seq == SQ_TUMBLE)
            return refuse(r, "TUMBLE has no steps to record into");
        if (q_rec_ending())
            return refuse(r, "A recording is ending at the bar");
        if (Q.arec)
            return refuse(r, "The session is being written into the arrangement");
        if (m_own_slot(&P.t[t].tl, P.t[t].clip) < 0)
            return refuse(r, "No room for another clip of its own: a track has 64");
        {   /* .. and no room for its item where it begins (617) */
            int at = Q.apos;
            if (Q.playing)
                q_arr_bar(&at);
            if (!m_arr_fits(&P.t[t].tl, at, 16))
                return refuse(r, "No room on the timeline: a track has 64 items");
        }
        if (q_rec_clip(t) >= 0)                         /* (a new clip of its session being recorded: it ends first, cut to its bars) */
            q_rec_cut(t, 0);
        if (!(P.afol >> t & 1))
            touch_project();
        r->result = q_rtl_start(t);
        touch_arr(t);
        Q.rec = 1;
        if (!Q.playing)
            q_play(1);
        break;
    case FC_FILL:
        Q.fill = k->a != 0;
        break;
    case FC_PREVIEW:
        if (!k->a) {
            d_preview(0, 0);
            break;
        }
        if (!g_prep || !g_prep->pcm)
            return refuse(r, "That sound could not be taken in");
        d_preview(g_prep->pcm, g_prep->frames);
        g_prep->pcm = 0;                                /* it is the player's now */
        break;
    case FC_AUDITION:
        if (k->a < 0 || k->a >= FD_NS)
            return refuse(r, "No such step");
        q_audition(t, &P.t[t].clip[c], k->a, k->b > 0 && P.t[t].type == TY_KIT ? k->b : -1);
        break;
    case FC_ARR_MODE:                                   /* (kept for old pages and tests: every track and strip to its arrangement, 1, or its session, 0: 517) */
        if ((P.afol != 0) != (k->a != 0) || (k->a && P.afol != FD_AFOL_ALL))
            touch_project();
        q_arr_mode(k->a);
        break;
    case FC_TIME_SHOW:                                  /* TIME, bars and beats or minutes and seconds: the Move's readings alone; the project's, no step of undo (610) */
        if (k->a < -1 || k->a > 1)
            return refuse(r, "No such way to show time");
        if (k->a >= 0 && P.tsec != (k->a != 0))
            P.tsec = (uint8_t)(k->a != 0), touch_project();
        r->result = P.tsec;
        break;
    case FC_REC_LANES:                                  /* knob moves into the lanes (1) or into the clips (0): the project's, no step of undo (518) */
        if (k->a < 0 || k->a > 1)
            return refuse(r, "No such way to record knob moves");
        if (P.rlanes != (k->a != 0))
            P.rlanes = (uint8_t)(k->a != 0), touch_project();
        if (!P.rlanes)
            q_touch_end();
        r->result = P.rlanes;
        break;
    case FC_ARR_BACK:                                   /* BACK TO ARRANGEMENT: every track and strip follows its arrangement again, from the playhead's place (517);
                                                           t given, that one alone (the arranger on the Move, engine work 3: 609) */
        if (t >= FD_NT + 3)
            return refuse(r, "No such track");
        if (t >= 0) {
            if (!(P.afol >> t & 1))
                touch_project();
            q_arr_follow(t, 1);
        } else {
            if (P.afol != FD_AFOL_ALL)
                touch_project();
            q_arr_mode(1);
        }
        r->result = P.afol;
        break;
    case FC_ARR_SEEK:
        if (rc_cut()) {                                 /* the playhead moved: what was recorded up to here is laid where it was (593) */
            const int stood = rc_get()->rn && !rc_get()->was;
            rec_land();
            if (stood)                                  /* .. under a render it is none (805): the song stands as it did before it, at the place asked for */
                q_play(0);
        }
        if (k->b == 1)                                  /* waits for the launch quantize while playing (611) */
            q_arr_jump(k->d == 1 ? k->a : k->a * 16);
        else if (k->d == 1)
            q_arr_seek16(k->a);
        else
            q_arr_seek(k->a);
        break;
    case FC_ARR_REC:
        if (k->a && !Q.arec)
            arr_take();                                 /* a new take: nothing written yet */
        q_arr_rec(k->a);
        if (!k->a)                                      /* what it wrote while it was on */
            for (i = 0; i < FD_NT; i++)
                touch_arr(i);
        break;

    /* ---------------------------------------------------------------- the project */
    case FC_TEMPO:
        if (k->b == 1)                                  /* (a TAP's first tempo: the page sends the taps after it without) */
            u_push_tempo("TEMPO");
        P.bpm = k->v < 20 ? 20 : k->v > 300 ? 300 : k->v;
        touch_project();
        break;
    case FC_MASTER:
        P.master = k->v < 0 ? 0 : k->v > 1 ? 1 : k->v;
        arr_write(FD_NT + 2, MX_LEVEL, q_mac_off(FD_NT + 2, SX_MIX_INST(2), 0, P.master));      /* (the master's level, while the session is written into the arrangement: 515; less
                                                                                                    what a macro adds as the lane plays: 815) */
        touch_project();
        break;
    case FC_KEY:
        P.root = (uint8_t)((k->a % 12 + 12) % 12), P.scale = (uint8_t)((k->b % FD_NSCALE + FD_NSCALE) % FD_NSCALE);
        touch_project();
        break;
    case FC_METRONOME:
        P.metro = (uint8_t)(k->a != 0);
        touch_project();
        break;
    case FC_PROJECT_COLOUR:
        P.col = (uint8_t)(k->a & 15);
        touch_project();
        break;
    case FC_HOST_SET:
        if (k->a == 0) q_rec_quant(k->b);
        else if (k->a == 1) d_click_level(k->b);
        else if (k->a == 2) q_count_in(k->b);
        else if (k->a == 3) q_clock_out(k->b);
        else if (k->a == 4) fd_host_fm1 = k->b != 0;
        else if (k->a == 5) ;                          /* WHEEL (docs/mockups/move-screen 33): the controls' alone; here it is only kept */
        else return refuse(r, "No such setting");
        break;
    case FC_CAPTURE: {
        static uint8_t taken[128 * 8];                  /* the audio thread's alone */
        const uint8_t *recs = blob;
        int n = nblob / 8;
        if (k->a == 1) {
            q_capture_clear();
            break;
        }
        if (P.t[t].type == TY_AUDIO || P.t[t].type == TY_EMPTY || P.t[t].seq == SQ_TUMBLE)
            return refuse(r, "This track keeps no notes to capture");
        /* with no notes of its own, the command takes the ones played and not recorded, which the engine keeps beside
         * the project; whoever listens is then told the command with its notes, which leans on nothing but the project */
        if (!blob || n < 1) {
            if (!q_capture_n(t))
                return refuse_code(r, FD_E_NOTHING_CAPTURED, "Nothing was played to capture");
            n = q_capture_take(t, c, taken, 128), recs = taken;
            if (fd_cmd_tap)
                fd_cmd_tap(k, recs, n * 8);
        }
        if (n > 128)
            n = 128;
        mark(t, c);
        touch_clip(t, c);
        r->result = q_capture_write(t, c, recs, n);
        break;
    }
    case FC_TRACK_CLEAR: {
        int ts;
        rec_end_on(k);                                  /* (383) */
        if (k->a == 1) {                                /* its clips alone */
            ts = track_keep(k, t, 0);
            for (i = 0; i < FD_NCA; i++)
                m_clip_init(&P.t[t].clip[i]), touch_clip(t, i);
            P.t[t].clip[0].used = 1, P.t[t].clip_sel = 0, P.t[t].na = 0;
            u_push_type("CLEAR CLIPS", t, ts);
        } else {
            ts = track_keep(k, t, ~(uint64_t)0 >> (64 - FD_NSLOT));
            m_track_init(&P.t[t], t, TY_EMPTY);
            for (i = 0; i < FD_NSLOT; i++)
                d_sample_none(t, i);
            for (i = 0; i < FD_NT; i++)                 /* nothing is routed into a track that is no longer there to take it */
                if ((P.t[i].evs | P.t[i].outs) >> t & 1)
                    P.t[i].evs &= (uint8_t)~(1u << t), P.t[i].outs &= (uint8_t)~(1u << t), m_route_fix(&P.t[i], i), touch_track(i);
            m_ids_fix(&P);
            u_push_type("REMOVE TRACK", t, ts);
        }
        memset(g_markh[t], 0, sizeof g_markh[t]);
        q_restart(t);
        touch_track(t), touch_arr(t);
        break;
    }
    case FC_TRACK_COPY: {
        const int a = k->a;
        uint32_t was[8 + FD_NMFX + FD_NMOD + 2 * FD_NSLOT], now[8 + FD_NMFX + FD_NMOD + 2 * FD_NSLOT];
        fd_track *d = &P.t[t];
        int ts, n = 0, j, c2;
        if (SXT(t) || SXT(a)) {                         /* a return over the other return, whole, as a track over another (276); the master and a track neither give nor take one */
            const int before = rm_cost(&P);
            const fd_res *q = rm_peek();
            if (!SXT(t) || !SXT(a) || t - FD_NT > 1 || a - FD_NT > 1)
                return refuse(r, "A return is copied over the other return only");
            if (a == t)
                break;
            u_push_strip_whole("COPY TRACK", t - FD_NT);
            memset(g_markhs[(t - FD_NT) % 3], 0, sizeof g_markhs[0]);     /* (its clips are the other's now: 290) */
            m_sx_copy(&P, a - FD_NT, t - FD_NT);
            if (q->budget > 0 && rm_cost(&P) > q->budget && rm_cost(&P) > before) {     /* more than the host can play at once: put back as it was, refused as one more device is */
                u_undo_drop();
                return refuse_code(r, FD_E_NO_ROOM, NO_ROOM);
            }
            touch_project();
            for (c2 = 0; c2 < FD_NC; c2++)
                touch_clip(t, c2);
            break;
        }
        if (a < 0 || a >= FD_NT)
            return refuse(r, "No such track to copy");
        if (a == t)
            break;
        {   /* more than the host can play at once with it there: refused, as one more device is */
            static fd_track tmp;
            const fd_res *q = rm_peek();
            int cost;
            tmp = *d, *d = P.t[a];
            cost = rm_cost(&P);
            *d = tmp;
            if (q->budget > 0 && cost > q->budget && cost > rm_cost(&P))
                return refuse_code(r, FD_E_NO_ROOM, NO_ROOM);
        }
        rec_end_on(k);                                  /* (383) */
        ts = track_keep(k, t, ~(uint64_t)0 >> (64 - FD_NSLOT));
        *d = P.t[a];
        if (d->col == 1 + t)                            /* (a chosen colour comes with it; a default one, or the default of this track, is this track's default: 548) */
            d->col = 0;
        m_route_fix(d, t);                              /* (it does not send itself its own sound or notes) */
        if (d->mon == MON_IN && d->type != TY_AUDIO)     /* (two tracks do not both play what comes in from outside unasked: the copy hears it while it is chosen) */
            d->mon = MON_AUTO;
        /* devices of its own: every id it came with is given up, and its clips' locks and its mappings follow the new ones */
        was[n++] = d->id_seq, was[n++] = d->id_src, was[n++] = d->id_mix;
        for (j = 0; j < FD_NINS; j++)
            was[n++] = d->id_ins[j];
        for (j = 0; j < FD_NMFX; j++)
            was[n++] = d->id_mfx[j];
        for (j = 0; j < FD_NMOD; j++)                   /* (its modulators too: review B2) */
            was[n++] = d->id_mod[j];
        for (j = 0; j < FD_NSLOT; j++)
            was[n++] = d->slot[j].id, was[n++] = d->slot[j].sid;
        d->id_seq = d->id_src = d->id_mix = 0;
        for (j = 0; j < FD_NINS; j++)
            d->id_ins[j] = 0;
        for (j = 0; j < FD_NMFX; j++)
            d->id_mfx[j] = 0;
        for (j = 0; j < FD_NMOD; j++)
            d->id_mod[j] = 0;
        for (j = 0; j < FD_NSLOT; j++)
            d->slot[j].id = d->slot[j].sid = 0;
        m_ids_fix(&P);
        n = 0, now[n++] = d->id_seq, now[n++] = d->id_src, now[n++] = d->id_mix;
        for (j = 0; j < FD_NINS; j++)
            now[n++] = d->id_ins[j];
        for (j = 0; j < FD_NMFX; j++)
            now[n++] = d->id_mfx[j];
        for (j = 0; j < FD_NMOD; j++)
            now[n++] = d->id_mod[j];
        for (j = 0; j < FD_NSLOT; j++)
            now[n++] = d->slot[j].id, now[n++] = d->slot[j].sid;
        for (c2 = 0; c2 < FD_NCA; c2++) {
            for (i = 0; i < d->clip[c2].nl; i++)
                for (j = 0; j < n; j++)
                    if (was[j] && d->clip[c2].l[i].inst == was[j]) {
                        d->clip[c2].l[i].inst = now[j];
                        break;
                    }
            for (i = 0; i < d->clip[c2].nlm; i++)       /* and the ways its lanes play */
                for (j = 0; j < n; j++)
                    if (was[j] && d->clip[c2].lm[i].inst == was[j]) {
                        d->clip[c2].lm[i].inst = now[j];
                        break;
                    }
        }
        for (i = 0; i < d->nal; i++)                    /* and its timeline's lanes of its devices (516) */
            for (j = 0; j < n; j++)
                if (was[j] && d->al[i].inst == was[j]) {
                    d->al[i].inst = now[j];
                    break;
                }
        for (i = 0; i < d->nmap; i++)
            for (j = 0; j < n; j++)
                if (was[j] && d->map[i].inst == was[j]) {
                    d->map[i].inst = now[j];
                    break;
                }
        for (i = 0; i < FD_NSLOT; i++) {
            float *dup = g_prep && i < 48 ? g_prep->tpcm[i] : 0;
            if (g_prep && i < 48)
                g_prep->tpcm[i] = 0;                    /* (the sampler's now, or let go there) */
            d_sample_copy2(a, i, t, i, dup, g_prep && i < 48 ? g_prep->tframes[i] : 0);
        }
        u_push_type("COPY TRACK", t, ts);
        memset(g_markh[t], 0, sizeof g_markh[t]);
        q_restart(t);
        touch_track(t), touch_arr(t);
        for (i = 0; i < FD_NCA; i++)
            touch_clip(t, i);
        break;
    }
    case FC_GRAB: {
        fd_track *tr = &P.t[t];
        const char *why = "";
        int slot;
        if (!g_prep || !g_prep->pcm || !g_prep->bars)
            return refuse(r, "Nothing is kept to grab yet");
        if ((tr->type == TY_SYNTH && !RADIO(t)) || tr->type == TY_EMPTY)
            return refuse(r, "This track has no place for a sound");
        slot = tr->type == TY_SAMPLER ? 0 : tr->type == TY_KIT ? kit_place(t, k->a, &why) : SPLACE(t, k->a);
        if (slot < 0)
            return refuse(r, why);
        if (RADIO(t) && !radio_room(t, slot, g_prep->frames, 2, r))
            return 0;
        q_hush(t);
        if (tr->type == TY_KIT && slot < FD_NPAD) {     /* the pad as it was is kept for undo; it keeps its routing, its mute and its solo */
            float strip[PS_NP];
            const uint32_t sid = tr->slot[slot].sid, mu = tr->pmute & (1u << slot), so = tr->psolo & (1u << slot);
            memcpy(strip, tr->slot[slot].strip, sizeof strip);
            pad_keep("GRAB", t, slot);
            memcpy(tr->slot[slot].strip, strip, sizeof strip), tr->slot[slot].sid = sid;
            tr->slot[slot].strip[PS_MODE] = PM_STACK;
            tr->pmute |= mu, tr->psolo |= so;
        } else                                          /* a sampler's, an audio track's or a radio's place as it was: a step of undo (docs/M0-AUDIT.md 131, 132) */
            grab_keep("GRAB", t, slot);
        if (RADIO(t))                                   /* the last bars become a radio's station (808) */
            tr->sblob[RXB_KEPT + slot] = (int16_t)(g_prep->bars * 16);
        m_pad_sample(&tr->slot[slot]);
        d_sample_set2(t, slot, g_prep->pcm, g_prep->frames, 2, FD_SR, g_prep->name);
        g_prep->pcm = 0;                                /* the sampler's now */
        if (g_prep->ref[0])
            snprintf(tr->slot[slot].path, sizeof tr->slot[slot].path, "%s", g_prep->ref);
        m_ids_fix(&P);
        r->result = g_prep->bars;
        touch_track(t);
        break;
    }
    case FC_SPEECH:
        P.speech = (uint8_t)(k->a < 0 ? 0 : k->a > 2 ? 2 : k->a);
        touch_project();
        break;
    case FC_ARR_LOOP:
        {                                               /* (d 1: in sixteenths; else in bars) */
            const int u = k->d == 1 ? 1 : 16;
            P.loop_a = (uint32_t)(k->a < 0 ? 0 : k->a > FD_ARR_END / u ? FD_ARR_END : k->a * u);
            P.loop_n = (uint32_t)(k->b < 0 ? 0 : k->b * u > 999 * 16 ? 999 * 16 : k->b * u);
        }
        touch_project();
        break;
    case FC_SCENE_NAME:
        if (k->a < 0 || k->a >= FD_NC)
            return refuse(r, "No such scene");
        name_from(P.scene[k->a], sizeof P.scene[0], blob, nblob);
        touch_project();
        break;
    case FC_PROJECT_NEW:
    case FC_PROJECT_DEMO: {
        const uint8_t speech = P.speech;                /* how the host speaks is the host's, whatever project is open (docs/M0-AUDIT.md 46) */
        halt();
        if (k->op == FC_PROJECT_NEW && k->a == 1)       /* a person's new project: every track empty, a device added where one is wanted */
            m_project_blank(&P);
        else
            m_project_init(&P);
        if (k->op == FC_PROJECT_DEMO)
            m_demo();
        P.speech = speech;
    }
        d_fresh();
        fd_host_sounds();
        marks_forget();
        u_clear();                                      /* the journal's steps are of the project that was open: undone here they would edit this one */
        g_epoch++;                                      /* a project replaced (488) */
        z_reset();                                      /* (its MIDI effects begin with nothing: a MONITOR's list was the last project's) */
        touch_all();
        break;
    case FC_PROJECT_LOAD:
        if (!g_prep || !g_prep->proj_ok)                /* it was parsed before it came here: all that is left is to take it. Refused before anything
                                                           stops: a recording, the clip held and the clock go on (383) */
            return refuse(r, "That is not a Feverdream project. Nothing changed");
        halt();
        g_prep->proj->speech = P.speech;                /* (a project's file may name a speech mode, from before it was the host's: it is not taken) */
        P = *g_prep->proj;
        d_fresh();
        fd_host_sounds();
        marks_forget();
        r->result = 1 | (g_prep->lost ? 2 : 0) | g_prep->notes;     /* opened; and what could not be brought across as it was */
        if (rm_park(&P))                                /* more than this host can play: its dearest effects are switched off, not lost */
            r->result |= 16;
        u_clear();                                      /* (as a new project does: no step of undo reaches back into the last one) */
        g_epoch++;
        z_reset();
        touch_all();
        break;
    case FC_PRESET_LOAD: {
        const fd_devtype *ty = g_prep ? g_prep->ptype : 0;
        const fd_param *par;
        int a = k->a, n;
        if (!ty)
            return refuse(r, g_prep && g_prep->why[0] ? g_prep->why : "That is not a Feverdream preset");
        par = ty->dev->par;
        if (ty->category == CAT_RETURN) {               /* a return's or the master's: into whichever is of that kind */
            if (ty->kind < 3) {                         /* the returns' own delay, reverb or chorus are no longer devices (part 35): into the return that holds the
                                                           chain's of that kind, each value at its place in its row; its RETURN level left as it is (docs/M0-AUDIT.md 233) */
                static const int CLS[3] = { IN_DELAY, IN_REVERB, IN_CHORUS }, BASE[3] = { FX_DL_TIME, FX_RV_SIZE, FX_CH_RATE }, LVL[3] = { FX_DL_LEVEL, FX_RV_LEVEL, FX_CH_LEVEL };
                const int kd = ty->kind, bus = P.ret_ins[0] == CLS[kd] ? 0 : P.ret_ins[1] == CLS[kd] ? 1 : -1;
                if (bus < 0)
                    return refuse(r, "No return holds that effect: put it on a return first");
                u_push_strips("PRESET", bus);                /* (a step of undo, as a track's preset: 234) */
                for (i = 0; i < ty->dev->npar; i++) {
                    const int id = par[i].id, at = kd == 2 && id >= FX_CH_VOICE ? 3 + id - FX_CH_VOICE : id - BASE[kd];
                    if (id < FX_NP && id != LVL[kd] && at >= 0 && at < FD_INSP)
                        P.retp[bus][at] = g_prep->pvals[id];
                }
                touch_project();
                r->result = kd;
                break;
            }
            for (i = 0; i < ty->dev->npar; i++)
                if (par[i].id < FX_NP)
                    P.fx[par[i].id] = g_prep->pvals[par[i].id];
            touch_project();
            r->result = ty->kind;
            break;
        }
        if (ty->category == CAT_MOD && (SXT(t) || (t >= 0 && t < FD_NT))) {     /* a modulator's (docs/DEVICES-PLAN.md 1.2): into slot a less FD_PLACE_MOD, or added; a
                                                         * track's, or a return's and the master's by the same code (m_mm: 248), as on a track (BETA-18-REVIEW-2 S2, docs/M0-AUDIT.md 313) */
            fd_mm *mm = m_mm(&P, t);
            const int n = mm_mod_n(mm);
            a -= FD_PLACE_MOD;
            if ((a < 0 || a >= n) && n >= FD_NMOD)
                return refuse(r, SXT(t) ? "Eight modulators already, which is all it holds" : "That track has eight modulators, which is all it holds");
            t < FD_NT ? u_push_chain("PRESET", t) : u_push_strips("PRESET", t - FD_NT);
            if (a < 0 || a >= n)
                a = mm_mod_add(mm, -1, ty->kind);
            else if (mm->mod[a] != ty->kind) {
                const int was = a;
                mm_mod_del(mm, a), a = mm_mod_add(mm, was, ty->kind);
            }
            for (i = 0; i < ty->dev->npar; i++)
                if (par[i].id < FD_INSP)
                    mm->modp[a][par[i].id] = g_prep->pvals[par[i].id];
            m_ids_fix(&P);
            m_mac_apply(&P, t, -1);                     /* what the macros hold stays where they hold it (review A4) */
            t < FD_NT ? touch_track(t) : touch_project();
            r->result = FD_PLACE_MOD + a;
            break;
        }
        if (SXT(t)) {                                   /* a return's or the master's place (264): an effect only, as a track's effect goes in */
            const int s = t - FD_NT, n0 = m_sx_n(&P, s);
            float *v;
            int16_t *bl;
            if (ty->category != CAT_FX)
                return refuse(r, ty->category == CAT_INSTRUMENT ? "A return or the master has no instrument: its chain is effects"
                                 : ty->category == CAT_MIDI ? "A return or the master takes no notes, so no MIDI effect"
                                 : "A return or the master holds effects and modulators only");
            const int dwp = s < 2 && a == 0 && n0 > 0 ? m_dw_param(ty->kind) : -1;        /* a return's first place: its DRY/WET is not the preset's, or the sound itself would be heard
                                                                                          * twice. As it was, where the same kind is there; else fully wet (docs/M0-AUDIT.md 780) */
            const float dww = dwp >= 0 && m_sx_kind(&P, s, 0) == ty->kind ? P.retp[s][dwp] : 1;
            if ((a < 0 || a >= n0) && n0 >= FD_NINS)
                return refuse(r, "Four effects already: take one out first");
            if (!room(cls(ty) - (a >= 0 && a < n0 ? cls(r_type_ins(m_sx_kind(&P, s, a))) : 0)))
                return refuse_code(r, FD_E_NO_ROOM, NO_ROOM);
            u_strips_hold();
            if (a < 0 || a >= n0)                       /* past the last effect: one more, of the preset's kind */
                m_sx_add(&P, s, ty->kind), a = m_sx_n(&P, s) - 1;
            else if (m_sx_kind(&P, s, a) != ty->kind)   /* another kind there: swapped in its place */
                m_sx_del(&P, s, a), m_sx_add(&P, s, ty->kind), m_sx_move(&P, s, n0 - 1, a);
            v = s < 2 && a == 0 ? P.retp[s] : P.xp[s][a];
            bl = P.xblob[s][a];
            for (i = 0; i < ty->dev->npar; i++)
                if (par[i].id < FD_INSP)
                    v[par[i].id] = g_prep->pvals[par[i].id];
            if (dwp >= 0)
                v[dwp] = dww;
            if (ty->blob && g_prep->has_blob)           /* its numbers beside its values (EQ 8's bands): the preset's, or a new one's, as a track's */
                memcpy(bl, g_prep->pblob, sizeof P.xblob[s][a]);
            else if (ty->blob)
                x_blob_init(ty->kind, bl);
            u_strips_keep(g_name ? g_name : "PRESET", s);
            touch_project();
            r->result = a;
            break;
        }
        if (t < 0 || t >= FD_NT)
            return refuse(r, "No such track");
        if (ty->category == CAT_PAD || ty->type == DT_SAMPLER) {    /* a kit's pad, or a sampler: the device, its values and the sound it names */
            const char *why = "";
            int pad;
            fd_slot *s;
            if (ty->type == DT_SAMPLER ? P.t[t].type != TY_SAMPLER : P.t[t].type != TY_KIT)
                return refuse(r, ty->type == DT_SAMPLER ? "A sampler's preset goes on a sampler track" : "A pad's preset goes on a kit's pad");
            /* (on a kit: the place said, a pad's or a layer's; with none said, the chosen pad's chosen layer) */
            pad = ty->type == DT_SAMPLER ? 0 : a < 0 || a >= FD_NSLOT + FD_NPAD ? m_cur_slot(&P.t[t]) : kit_place(t, a, &why);
            if (pad < 0)
                return refuse(r, why);
            s = &P.t[t].slot[pad];
            if (ty->type == DT_DRUM) {
                if (s->src != SRC_DRUM)
                    s->id = 0;                          /* the pad holds another device now */
                s->src = SRC_DRUM;
                memcpy(s->d, g_prep->pvals, sizeof s->d);
            } else {
                if (s->src != SRC_SAMPLE)
                    s->id = 0;
                s->src = SRC_SAMPLE;
                memcpy(s->p, g_prep->pvals, sizeof s->p);
            }
            snprintf(s->path, sizeof s->path, "%s", g_prep->ppath);
            if (ty->type == DT_SAMPLER)
                snprintf(P.t[t].dname, sizeof P.t[t].dname, "%s", g_prep->pname);     /* a sampler track goes by its preset's name */
            fd_host_slot_sound(t, pad);                 /* its sound, from what it names: the host finds it, or marks it missing */
            m_mac_apply(&P, t, -1);                     /* what the track's macros hold stays where they hold it (review A4) */
            touch_track(t);
            r->result = pad;
            break;
        }
        if (ty->category == CAT_INSTRUMENT) {
            /* b 1: a synth's chain (docs/M0-AUDIT.md 139), its effects and what reaches them in place of the track's,
             * as a kit's chain does (138). The track as it was is one step of undo, its mappings and sounds with it */
            const int chain = k->b & 1, elas = chain && (ty->kind == EN_ELASTI || P.t[t].engine == EN_ELASTI);
            const fd_track *ch = chain && g_prep && g_prep->kit_ok ? &g_prep->proj->t[0] : 0;
            const uint64_t own = own_sounds(t, ty->kind, ty->kind == EN_ELASTI && g_prep && (g_prep->ppath[0] || g_prep->has_pool));
            int k_ts = -1, conv = 0;
            if (chain && !ch)
                return refuse(r, "That is not a Feverdream chain");
            if (P.t[t].type != TY_SYNTH) {              /* b 2: the track becomes a synth track for the rack, its clips kept, as one step of undo with the load (7.4) */
                if (!chain || !(k->b & 2))
                    return refuse(r, chain ? "A synth's chain goes on a synth track" : "A synth's preset goes on a synth track");
                k_ts = track_keep(k, t, ~(uint64_t)0 >> (64 - FD_NSLOT)), conv = 1;
                m_track_type(&P.t[t], t, TY_SYNTH);
                for (i = 0; i < FD_NSLOT; i++)          /* (a kit's sounds are not the synth's) */
                    d_sample_none(t, i);
                memset(g_markh[t], 0, sizeof g_markh[t]);
            }
            if (!chain && !room(cls(ty) - cls(r_type_engine(P.t[t].engine))))
                return refuse_code(r, FD_E_NO_ROOM, NO_ROOM);
            if (chain && !conv)
                k_ts = track_keep(k, t, own | (elas ? 0xFFFFu : 0));      /* (an ELASTICAT's sixteen sounds kept too; a radio's and a WAVES' own: 808) */
            else if (!chain)                            /* (a rack onto a track made a synth's for it is LOAD RACK's one step, the track kept above: a PRESET step
                                                         *  too was a second undo that wrote a synth's chain over the kit, docs/M0-AUDIT.md 159) */
                chain_keep("PRESET", t, own);
            if (chain && !conv)
                places_none(t, own);
            if (!chain && ty->kind == EN_BRACKISH)
                bk_keep(t);                             /* (a step of its own history too, 756) */
            if (!chain && ty->kind == EN_BADREC)
                rx_keep(t);
            if (ty->kind != P.t[t].engine)
                d_all_off(t);                           /* another instrument: nothing of the old one is left ringing */
            else
                bk_own(t);                              /* (a BRACKISH's own preset: what its steps threw is gone, what swims in it swims on: 755) */
            if (ty->kind == EN_BADREC && P.t[t].engine == EN_BADREC)
                rx_own(t);
            {
                const int was = conv ? -1 : P.t[t].engine;
                m_engine_set(&P.t[t], ty->kind, g_prep->ppreset);
                m_engine_layout(&P.t[t], was);
            }
            for (i = 0; i < ty->dev->npar; i++)
                if (par[i].id < FD_NSYNV)
                    P.t[t].synth[par[i].id] = g_prep->pvals[par[i].id];
            if (g_prep->has_blob && ty->blob)            /* its data beside its values: STRUM's edited shapes (docs/DEVICES-PLAN.md 1.1.2) */
            {
                int16_t was[RX_BLOB];
                memcpy(was, P.t[t].sblob, sizeof was);
                memcpy(P.t[t].sblob, g_prep->pblob, sizeof P.t[t].sblob);
                if (ty->kind == EN_BADREC)              /* its universe, and its kept moments if it has any; the sounds the stations play are the track's own (808) */
                    rx_blob_loaded(P.t[t].sblob, was);
            }
            snprintf(P.t[t].dname, sizeof P.t[t].dname, "%s", g_prep->pname);     /* the synth goes by its preset's name */
            bk_named(&P.t[t]);
            if (ty->kind == EN_ELASTI && g_prep->ppath[0]) {            /* ELASTICAT's preset names the sound it reads, as a sampler's does (docs/M0-AUDIT.md 110) */
                snprintf(P.t[t].slot[0].path, sizeof P.t[t].slot[0].path, "%s", g_prep->ppath);
                fd_host_slot_sound(t, 0);
            }
            if (ty->kind == EN_QUARTET) {               /* QUARTET's sequences, in the preset (9.12); a preset with none leaves it with none */
                const fd_track *z = g_prep->pzones;
                memset(P.t[t].qlen, 0, sizeof P.t[t].qlen), P.t[t].qfresh = 0;
                if (z)
                    memcpy(P.t[t].qlen, z->qlen, sizeof z->qlen), memcpy(P.t[t].qs, z->qs, sizeof z->qs);
            }
            if (ty->kind == EN_ZONES) {                 /* ZONES' zones and their sounds; a preset with none leaves it with none (second reader 147) */
                fd_track *tr = &P.t[t];
                const fd_track *z = g_prep->pzones;
                int s2;
                tr->nzone = z ? z->nzone : 0, tr->zsel = z ? z->zsel : 0;
                memset(tr->zone, 0, sizeof tr->zone);
                if (z)
                    memcpy(tr->zone, z->zone, sizeof tr->zone), memcpy(tr->zgrp, z->zgrp, sizeof tr->zgrp);
                else
                    memset(tr->zgrp, 0, sizeof tr->zgrp);
                for (s2 = 0; s2 < FD_NSLOT; s2++) {
                    memset(&tr->slot[s2], 0, sizeof tr->slot[s2]);
                    if (z && s2 < z->nzone)
                        snprintf(tr->slot[s2].path, sizeof tr->slot[s2].path, "%s", z->slot[s2].path);
                }
            }
            if (ty->kind == EN_ELASTI && g_prep->has_pool) {            /* .. and the rest of its sixteen (docs/M0-AUDIT.md 111): a place it does not name holds nothing */
                int s2;
                for (s2 = 1; s2 < 16; s2++) {
                    snprintf(P.t[t].slot[s2].path, sizeof P.t[t].slot[s2].path, "%s", g_prep->ppool[s2][0] ? g_prep->ppool[s2] : "builtin:16");
                    P.t[t].slot[s2].src = SRC_SAMPLE;
                    fd_host_slot_sound(t, s2);
                }
            }
            if (chain) {
                fd_track *tr = &P.t[t];
                const int rack = g_prep->rack;          /* a rack brings its MIDI effects, modulators and macros as well (docs/DEVICES-PLAN.md 1.3) */
                memcpy(tr->ins, ch->ins, sizeof tr->ins), memcpy(tr->insp, ch->insp, sizeof tr->insp), memcpy(tr->iblob, ch->iblob, sizeof tr->iblob);
                memset(tr->id_ins, 0, sizeof tr->id_ins);       /* the chain's effects are new devices here */
                tr->off = (uint8_t)((tr->off & (OFF_SEQ | OFF_SOUND)) | (ch->off & ~(OFF_SEQ | OFF_SOUND)));
                if (rack)
                    rack_take(t, ch);
                m_ids_fix(&P);
                {                                       /* an older chain: what the track's modulators move on what stays (the mix, the MIDI effects, the modulators) is kept */
                    int n = 0;
                    for (i = 0; i < tr->nmap && !rack; i++)     /* (and what the track's own macros hold there: its macros stay too) */
                        if ((tr->map[i].layer == ML_MOD || tr->map[i].layer == ML_MAC) && m_map_stays(tr, tr->map[i].inst))
                            tr->map[n++] = tr->map[i];
                    tr->nmap = (uint8_t)n;
                }                                       /* then its mappings, each finding the device where the chain said it sits: 0 the instrument, 2 an effect; a rack's, 4 to 6 */
                for (i = 0; i < ch->nmap; i++) {
                    const fd_map *m = &ch->map[i];
                    const uint32_t id = place_id(tr, m->inst);
                    if (id && tr->nmap < FD_NMAP && (rack || (m->layer != ML_MOD && FD_MAP_WHAT(m->inst) <= 3)))
                        tr->map[tr->nmap] = *m, tr->map[tr->nmap++].inst = id;
                }
                m_mac_apply(&P, t, -1);                 /* a rack's own macros, or the track's that stay, hold their values (review A4) */
                x_insert_reset(t);
                u_push_type("LOAD RACK", t, k_ts);
                if (conv)
                    q_restart(t);
                if (elas)
                    fd_host_track_sounds(t);
                if (rm_park(&P))                        /* more than this host can play: effects are switched off until it fits */
                    touch_all();
                touch_track(t);
                r->result = -1;
                break;
            }
            m_mac_apply(&P, t, -1);                     /* what the track's macros hold stays where they hold it (review A4) */
            touch_track(t);
            r->result = -1;
            break;
        }
        if (ty->category == CAT_MIDI) {                /* a MIDI effect's (docs/DEVICES-PLAN.md 1.1): into the zone at place a less FD_PLACE_MFX, or added */
            fd_track *tr = &P.t[t];
            a -= FD_PLACE_MFX, n = m_mfx_n(tr);
            if (tr->type == TY_AUDIO)
                return refuse(r, "An audio track has no notes for a MIDI effect");
            if ((a < 0 || a >= n) && n >= FD_NMFX)
                return refuse(r, "That track has four MIDI effects, which is all it holds");
            u_push_chain("PRESET", t);
            if (a < 0 || a >= n)
                a = m_mfx_add(tr, -1, ty->kind);
            else if (tr->mfx[a] != ty->kind)
                m_mfx_set(tr, a, ty->kind);
            for (i = 0; i < ty->dev->npar; i++)
                if (par[i].id < FD_INSP)
                    tr->mfxp[a][par[i].id] = g_prep->pvals[par[i].id];
            if (g_prep->has_blob && ty->blob)            /* and its patterns or its own chord (docs/DEVICES-PLAN.md 1.1.2) */
                memcpy(tr->mblob[a], g_prep->pblob, sizeof tr->mblob[a]);
            else if (ty->blob)                          /* (a preset without them: the device's own, not what was there) */
                z_blob_init(ty->kind, tr->mblob[a]);
            q_hush(t);
            m_mac_apply(&P, t, -1);                     /* what the track's macros hold stays where they hold it (review A4) */
            touch_track(t);
            r->result = FD_PLACE_MFX + a;
            break;
        }
        n = m_insert_n(&P.t[t]);
        if ((a < 0 || a >= n) && n >= FD_NINS)
            return refuse(r, "That track has four effects, which is all it holds");
        if (!room(cls(ty) - (a >= 0 && a < n ? cls(r_type_ins(P.t[t].ins[a])) : 0)))
            return refuse_code(r, FD_E_NO_ROOM, NO_ROOM);
        u_push_chain("PRESET", t);
        if (a < 0 || a >= n)                            /* past the last effect: one more, of the preset's kind */
            a = m_insert_add(&P.t[t], -1, ty->kind);
        else if (P.t[t].ins[a] != ty->kind)
            m_insert_set(&P.t[t], a, ty->kind);         /* another kind of effect there: another device */
        for (i = 0; i < ty->dev->npar; i++)
            if (par[i].id < FD_INSP)
                P.t[t].insp[a][par[i].id] = g_prep->pvals[par[i].id];
        if (ty->blob) {                                 /* its numbers beside its values (EQ 8's bands): the preset's, or a new one's */
            if (g_prep->has_blob)
                memcpy(P.t[t].iblob[a], g_prep->pblob, sizeof P.t[t].iblob[a]);
            else
                x_blob_init(ty->kind, P.t[t].iblob[a]);
        }
        x_insert_reset(t);
        m_mac_apply(&P, t, -1);            /* what the track's macros hold stays where they hold it (review A4) */
        touch_track(t);
        r->result = a;
        break;
    }
    case FC_KIT_LOAD: {
        int k_ts;
        fd_track *tr = SXT(t) ? 0 : &P.t[t];
        const fd_track *kit = g_prep && g_prep->kit_ok ? &g_prep->proj->t[0] : 0;
        if (!kit)
            return refuse(r, "That is not a Feverdream kit");
        if ((k->b & 4) || g_prep->fxr)                  /* an effects rack (281): its effects alone onto a track, or with its macros and modulators onto a return */
            return fx_rack_load(k, t, kit, r);
        if (!tr)
            return refuse(r, "A return or the master has no instrument: its chain is effects");
        if (tr->type != TY_KIT && (!(k->b & 1) || !(k->b & 2)))
            return refuse(r, "A kit goes on a kit track");
        k_ts = track_keep(k, t, ~(uint64_t)0 >> (64 - FD_NSLOT));     /* the track as it was, with its sounds: a step of undo (docs/M0-AUDIT.md 99) */
        if (tr->type != TY_KIT) {                       /* b 3: a rack, and the track becomes a kit track for it, its clips kept (7.4) */
            m_track_type(tr, t, TY_KIT);
            memset(g_markh[t], 0, sizeof g_markh[t]);
        }
        /* b 1: a chain, the kit with its effects in place of the track's; else the kit alone, and the track's effects,
         * with what reaches them, stay as they are, as Live keeps the effects after a Drum Rack (docs/M0-AUDIT.md 138) */
        const int chain = k->b & 1, rack = chain && g_prep->rack;       /* a rack: its MIDI effects, modulators and all it maps come too (docs/DEVICES-PLAN.md 1.3) */
        fd_map keep[FD_NMAP];
        int nkeep = 0, j;
        for (i = 0; i < tr->nmap && !chain; i++)       /* what reaches the track's own effects: kept beside the kit's */
            for (j = 0; j < FD_NINS; j++)
                if (tr->id_ins[j] && tr->map[i].inst == tr->id_ins[j] && tr->map[i].layer != ML_MAC && nkeep < FD_NMAP)     /* (not a macro's: the kit's macros take the place of the track's) */
                    keep[nkeep++] = tr->map[i];
        for (i = 0; i < tr->nmap && !rack; i++)         /* .. and what the track's modulators move on what stays: the mix, the MIDI effects, the modulators */
            if (tr->map[i].layer == ML_MOD && m_map_stays(tr, tr->map[i].inst) && nkeep < FD_NMAP)
                keep[nkeep++] = tr->map[i];
        snprintf(tr->dname, sizeof tr->dname, "%s", g_prep->pname);       /* the rack is called what its kit is (docs/M0-AUDIT.md 64) */
        for (i = 0; i < FD_NPAD; i++) {                 /* both banks: a kit's second was left behind until now (section 64) */
            const uint32_t id = tr->slot[i].src == kit->slot[i].src ? tr->slot[i].id : 0, sid = tr->slot[i].sid;
            tr->slot[i] = kit->slot[i];
            tr->slot[i].id = id, tr->slot[i].sid = sid; /* the same kind of device on a pad keeps its id: a step's lock still finds it */
        }
        for (i = FD_NPAD; i < FD_NSLOT; i++)            /* its pads' further layers, in the kit's places: new devices here (docs/M0-AUDIT.md 82) */
            tr->slot[i] = kit->slot[i], tr->slot[i].id = 0;
        memcpy(tr->lay, kit->lay, sizeof tr->lay), tr->lay_sel = 0;
        m_lay_fix(tr);
        if (chain) {
            memcpy(tr->ins, kit->ins, sizeof tr->ins), memcpy(tr->insp, kit->insp, sizeof tr->insp), memcpy(tr->iblob, kit->iblob, sizeof tr->iblob);
            memset(tr->id_ins, 0, sizeof tr->id_ins);   /* the kit's effects are new devices here */
            tr->off = (uint8_t)((tr->off & (OFF_SEQ | OFF_SOUND)) | (kit->off & ~(OFF_SEQ | OFF_SOUND)));
        }
        if (rack)
            rack_take(t, kit);
        m_ids_fix(&P);                                  /* (its devices have their ids from here on) */
        tr->nmac = kit->nmac, memcpy(tr->mac, kit->mac, sizeof tr->mac), memcpy(tr->macname, kit->macname, sizeof tr->macname);
        tr->nmap = 0;                                   /* the kit's macros and mappings, in place of the track's: each finds the device where the kit said it sits (docs/M0-AUDIT.md 80) */
        for (i = 0; i < kit->nmap; i++) {
            const fd_map *m = &kit->map[i];
            const int what = FD_MAP_WHAT(m->inst);
            const uint32_t id = place_id(tr, m->inst);
            if (id && tr->nmap < FD_NMAP && (rack || ((chain || what != 2) && what <= 3 && m->layer != ML_MOD)))
                tr->map[tr->nmap] = *m, tr->map[tr->nmap++].inst = id;
        }
        for (i = 0; i < nkeep && tr->nmap < FD_NMAP; i++)
            tr->map[tr->nmap++] = keep[i];
        m_mac_apply(&P, t, -1);
        if (chain)
            x_insert_reset(t);
        u_push_type("LOAD KIT", t, k_ts);
        memset(g_markh[t], 0, sizeof g_markh[t]);
        fd_host_track_sounds(t);                        /* a sound on each pad, from what the kit names */
        q_restart(t);
        if (rm_park(&P))                                /* the kit made the project more than this host can play: effects are switched off until it fits */
            touch_all();
        touch_track(t);
        r->result = g_prep->kit_left;
        break;
    }
    case FC_SOUNDS_CLEAN: {
        int n = 0, t2, s;
        for (t2 = 0; t2 < FD_NT; t2++) {
            fd_track *tr = &P.t[t2];
            for (s = 0; s < 16; s++) {
                int used = tr->type == TY_KIT || (tr->type == TY_SAMPLER && s == 0) || (RADIO(t2) ? s < RX_NS && rx_kept_len(t2, s) : SOUNDS(t2)) || (ZONES_T(t2) && s < tr->nzone);  /* (an ELASTICAT's or a WAVES' sixteen are its own to keep; a ZONES' zones name theirs) */
                if (!used && tr->type == TY_AUDIO)
                    used = au_used(t2) >> s & 1;        /* (what a copied clip or scene plays is in use too: 397, 604) */
                if (!used && strncmp(tr->slot[s].path, "builtin:", 8)) {
                    d_sample_builtin(t2, s, 16);
                    tr->slot[s].src = SRC_SAMPLE;
                    n++, touch_track(t2);
                } else if (used && !strncmp(tr->slot[s].path, "proj:", 5) && g_prep && g_prep->names && tr->slot[s].src == SRC_SAMPLE)
                    snprintf(g_prep->names[g_prep->nnames++], 64, "%s", tr->slot[s].path + 5);
            }
            /* a kit's second bank and its pads' further layers name stored sounds too (docs/M0-AUDIT.md 82): they
             * are still wanted. (Until now only the first sixteen places were asked, so a stored sound on a pad of
             * the second bank was let go as one nothing named) */
            for (s = 16; s < FD_NSLOT && (tr->type == TY_KIT || (ZONES_T(t2) && s < tr->nzone)); s++)     /* .. and so do a ZONES' zones past the sixteenth */
                if (!strncmp(tr->slot[s].path, "proj:", 5) && g_prep && g_prep->names && tr->slot[s].src == SRC_SAMPLE && (s < FD_NPAD || tr->slot[s].of || ZONES_T(t2)))
                    snprintf(g_prep->names[g_prep->nnames++], 64, "%s", tr->slot[s].path + 5);
        }
        if (g_prep)
            g_prep->names_ok = 1;
        u_clear();                                      /* a step of undo could ask for a sound that is gone */
        r->result = n;
        break;
    }
    case FC_SCLIP: {                                    /* a strip's clips (docs/M0-AUDIT.md 230) */
        const int s = k->a, op = k->b, dd = k->d;
        fd_clip *cl;
        if (s < 0 || s > 2)
            return refuse(r, "No such strip");
        cl = &P.sclip[s][P.ssel[s] % FD_NCA];     /* (its timeline's own clips too: answer 17, 519) */
        if (op == 0 || op == 2) {
            if (dd < 0 || dd >= (op == 2 ? FD_NCA : FD_NC) || (dd >= FD_NC && !P.sclip[s][dd].used))     /* (2 chooses a timeline-only clip too, to be edited:
                                                                                                         answer 17, 519; its player keeps its session clip) */
                return refuse(r, "No such clip");
            if (op == 0)
                session(FD_NT + s), q_slaunch(s, dd, Q.playing ? ((int)k->v >= 0 && (int)k->v < LAT_N ? (int)k->v : P.launch % LAT_N) : LAT_ONCE);
            else
                P.ssel[s] = (uint8_t)dd, touch_project();
            break;
        }
        if (op == 1) {
            session(FD_NT + s);                         /* (a strip's launch or stop: to its session, 517) */
            q_slaunch(s, -1, (int)k->v >= 0 && (int)k->v < LAT_N ? (int)k->v : P.launch % LAT_N);
            break;
        }
        if (op == 10 || op == 12) {                     /* 10: the chosen clip copied to clip d; 12: clip d deleted, nothing in it (the page's, 237) */
            if (dd < 0 || dd >= FD_NC)
                return refuse(r, "No such clip");
            if (op == 10 && dd == P.ssel[s])
                break;
            sx_keep(g_name ? g_name : op == 10 ? "COPY CLIP" : "DELETE CLIP", s, dd);
            if (op == 10) P.sclip[s][dd] = *cl;
            else {
                if (Q.sx[s].clip == dd)
                    q_slaunch(s, -1, LAT_ONCE);
                m_clip_init(&P.sclip[s][dd]);
            }
            touch_project();
            break;
        }
        if (op == 11) {                                 /* 11: the chosen clip named, its name the blob (237) */
            char nm[sizeof cl->name];
            const int nb = nblob < (int)sizeof nm - 1 ? nblob : (int)sizeof nm - 1;
            if (nb > 0) memcpy(nm, blob, (size_t)nb);
            nm[nb > 0 ? nb : 0] = 0;
            sx_keep(g_name ? g_name : "NAME", s, P.ssel[s]);
            snprintf(cl->name, sizeof cl->name, "%s", nm), cl->used = 1;
            touch_project();
            break;
        }
        if (op < 3 || op > 9)
            return refuse(r, "No such thing to do to that clip");
        if (!(k->flags & FD_CF_CONT))                   /* a step of undo, as a track's clip's edit is */
            sx_keep(g_name ? g_name : "EDIT", s, P.ssel[s]);
        if (op == 3) cl->len = (uint16_t)(dd < 1 ? 1 : dd > FD_NS - m_clip_start(cl) ? FD_NS - m_clip_start(cl) : dd);
        else if (op == 4) cl->speed = (uint8_t)(dd < 0 ? 0 : dd > 7 ? 7 : dd);
        else if (op == 5) {                             /* (another first page: from its first step, as CLIP_SPAN's rule, 531) */
            const uint16_t la2 = (uint16_t)(dd < 0 ? 0 : dd >= FD_NPAGE ? FD_NPAGE - 1 : dd);
            if (la2 != cl->la)
                cl->la = la2, cl->lo = 0;
        }
        else if (op == 6) cl->dir = (uint8_t)((dd < 0 ? 0 : dd) % DIR_N);
        else if (op == 7) cl->nl = 0;
        else if (op == 8) {
            int j2;
            for (j2 = cl->nl - 1; j2 >= 0; j2--)
                if (cl->l[j2].step == dd)
                    memmove(&cl->l[j2], &cl->l[j2 + 1], (size_t)(cl->nl - j2 - 1) * sizeof cl->l[0]), cl->nl--;
        } else if (op == 9)
            m_clip_double(cl);
        cl->used = 1;
        if (cl->len > FD_NS - m_clip_start(cl))
            cl->len = (uint16_t)(FD_NS - m_clip_start(cl));
        m_clip_fit(cl);
        touch_project();
        break;
    }
    case FC_SLOCK: {                                    /* a lock on a strip's step (230) */
        const int s = k->a, ci = P.ssel[s < 0 || s > 2 ? 0 : s] % FD_NCA;
        int dv = k->dv, id = k->d, step = k->b;
        uint32_t inst = 0;
        fd_clip *cl;
        if (s < 0 || s > 2)
            return refuse(r, "No such strip");
        cl = &P.sclip[s][ci];
        if (step < 0) {                                 /* with Record on: the step its clip plays now */
            if (!Q.rec || !Q.playing || Q.sx[s].clip != ci || Q.sxcur[s] < 0)
                return refuse(r, "Hold a step to lock a value on it");
            step = Q.sxcur[s];
        }
        if (step >= FD_NS || !(k->v == k->v))
            return refuse(r, "No such step");
        if (dv >= DV_DELAY && dv <= DV_CHORUS && s < 2 && !P.ret_ins[s]) {      /* a return's own delay, reverb or chorus: the chain's kind of it, its values kept, so a lock has a row to hold */
            static const int BASE[3] = { FX_DL_TIME, FX_RV_SIZE, FX_CH_RATE };
            const int kd = dv - DV_DELAY;
            id = kd == 2 && id >= FX_CH_VOICE ? 3 + id - FX_CH_VOICE : id - BASE[kd];
            m_sx_chainify(&P, s);
            dv = m_return_dv(&P, s);
        }
        if (DV_SMIX_S(dv) == s) inst = SX_MIX_INST(s);
        else if (DV_RET_BUS(dv) == s) inst = P.id_fx[s];
        else if (DV_SFX_S(dv) == s) inst = P.xid[s][DV_SFX_I(dv)];
        if (!inst || id < (k->pad == 1 ? -1 : 0) || id >= (DV_SMIX_S(dv) >= 0 ? 3 : FD_INSP) || (id >= 0 && !m_sx_param(&P, s, inst, id)))     /* (a return's mute is no lock: 265) */
            return refuse(r, "No such value on that return or the master");     /* (a value its device has, review 11) */
        if (!(k->flags & FD_CF_CONT))
            sx_keep(g_name ? g_name : k->pad == 1 ? "UNLOCK" : "LOCK", s, ci);
        if (k->pad == 1) {                              /* pad 1: that lock taken off the step; id -1, every one of that device's there (the page's lanes, 237) */
            int j;
            for (j = cl->nl - 1; j >= 0; j--)
                if (cl->l[j].step == step && cl->l[j].inst == inst && (id < 0 || cl->l[j].param == id))
                    memmove(&cl->l[j], &cl->l[j + 1], (size_t)(cl->nl - j - 1) * sizeof cl->l[0]), cl->nl--;
            touch_project();
            break;
        }
        if (!m_lock_set(cl, step, inst, id, m_lock_clamp(m_sx_param(&P, s, inst, id), k->v)))     /* (held to what the value may be, as a track's: review 11) */
            return refuse(r, "That clip has no room for another lock");
        if (!m_step_notes(cl, step, 0))                 /* a lock puts the step on, as a hold and a knob do on a track's (part 37; 242) */
            m_note_add(cl, step, 60, 100, FD_SUB, 0);
        cl->used = 1;
        touch_project();
        break;
    }
    case FC_SSTEP: {                                    /* a step of a strip's clip, as a track's (part 37; docs/M0-AUDIT.md 242) */
        const int s = k->a, step = k->b, op = k->d;
        const int v = (int)lroundf(k->v);
        fd_clip *cl;
        int j2;
        if (s < 0 || s > 2)
            return refuse(r, "No such strip");
        cl = &P.sclip[s][P.ssel[s] % FD_NCA];     /* (its timeline's own clips too: answer 17, 519) */
        if (op == 7) {                                  /* 7: a track's SEQ tool on the clip (STEP_TOOL's): b the tool + 16 x the page (0 its loop), v the amount (244) */
            static const fd_track none;                 /* (a strip's steps are one row, of no pitch it sounds: the tools take it as a synth's) */
            const int tool = step & 15, pg = step >> 4;
            int a0 = -1, n0 = 0;
            if (tool >= TL_N)
                return refuse(r, "No such tool");
            if (pg >= 1) {
                const int end = m_clip_start(cl) + cl->len, full = cl->pages * 16, reach = end > full - 16 ? end : full;
                a0 = (pg - 1) * 16;
                if (a0 >= reach || a0 >= FD_NS)
                    return refuse(r, "No such page");
                n0 = reach - a0 < 16 ? reach - a0 : 16;
            }
            if (!(k->flags & FD_CF_CONT))
                sx_keep(g_name ? g_name : "STEP TOOL", s, P.ssel[s]);
            r->result = m_tool_span(&none, cl, tool, tool == TL_EUCLID || tool == TL_INVERT || tool == TL_DENSITY ? 60 : -1, v, 100, FD_SUB, a0, n0);
            cl->used = 1;
            m_clip_fit(cl);
            touch_project();
            break;
        }
        if (step < 0 || step >= FD_NS || op < 0 || op > 6)
            return refuse(r, "No such step");
        if ((op == 1 || op == 2) && !m_step_notes(cl, step, 0))       /* (its length and nudge are its note's; its trig's values an off step keeps, as a track's) */
            return refuse(r, "That step is off: put it on first");
        if (!(k->flags & FD_CF_CONT))
            sx_keep(g_name ? g_name : op == 0 ? "STEP" : "STEP VALUE", s, P.ssel[s]);
        if (op == 0) {
            const int on = v < 0 ? !m_step_notes(cl, step, 0) : v != 0;
            if (on && !m_step_notes(cl, step, 0))
                m_note_add(cl, step, 60, 100, FD_SUB, 0);
            else if (!on)
                m_step_clear(cl, step);          /* off: its locks and its values go with it, as a track's step's */
            r->result = on;
        } else
            for (j2 = 0; j2 < cl->nn; j2++)
                if (cl->n[j2].step == step) {
                    if (op == 1) cl->n[j2].len = (uint16_t)(v < 1 ? 1 : v > 65535 ? 65535 : v);
                    else if (op == 2) cl->n[j2].micro = (int8_t)(v < -23 ? -23 : v > 23 ? 23 : v);
                }
        if (op == 3) cl->t[step].chance = (uint8_t)(v < 0 ? 0 : v > 100 ? 100 : v);
        else if (op == 4) cl->t[step].cond = (uint8_t)(v < 0 ? 0 : v > 255 ? 255 : v);
        else if (op == 5) cl->t[step].func = (uint8_t)(v < 0 ? 0 : v > 255 ? 255 : v);
        else if (op == 6) cl->t[step].amt = (int8_t)(v < -127 ? -127 : v > 127 ? 127 : v);
        cl->used = 1;
        m_clip_fit(cl);
        touch_project();
        break;
    }
    case FC_STRIP_FX: {                                 /* a step of undo, as a track's effects put in, taken out, moved and switched (docs/M0-AUDIT.md 234) */
        const int s = k->a, op = k->b, pl = k->d, to = (int)k->v;
        if (s < 0 || s > 2)
            return refuse(r, "No such strip");
        u_strips_hold();
        if (op == 0) {
            const fd_devtype *ty = pl > IN_NONE && pl <= 255 ? r_type_ins(pl) : 0;
            if (!ty)
                return refuse(r, "No such effect to put there");
            if (m_sx_n(&P, s) >= FD_NINS)
                return refuse(r, "Four effects already: take one out first");
            if (!room(cls(ty)))
                return refuse_code(r, FD_E_NO_ROOM, NO_ROOM);
            m_sx_add(&P, s, pl);
            r->result = m_sx_n(&P, s) - 1;
        } else if (op == 1) {
            if (!m_sx_del(&P, s, pl))
                return refuse(r, "No effect there");
        } else if (op == 2) {
            if (!m_sx_move(&P, s, pl, to))
                return refuse(r, "No effect there to move");
        } else if (op == 3) {
            if (pl < 0 || pl >= m_sx_n(&P, s))
                return refuse(r, "No effect there");
            P.xoff = (uint16_t)(to ? P.xoff & ~(1u << (s * 4 + pl)) : P.xoff | 1u << (s * 4 + pl));
        } else if (op == 5) {                           /* 5: the effect at pl swapped for kind v, in its place: one command, refused whole (review 13) */
            const fd_devtype *ty = to > IN_NONE && to <= 255 ? r_type_ins(to) : 0;
            const int n5 = m_sx_n(&P, s);
            if (!ty)
                return refuse(r, "No such effect to put there");
            if (pl < 0 || pl >= n5)
                return refuse(r, "No effect there");
            if (!room(cls(ty) - cls(r_type_ins(m_sx_kind(&P, s, pl)))))
                return refuse_code(r, FD_E_NO_ROOM, NO_ROOM);
            m_sx_del(&P, s, pl), m_sx_add(&P, s, to), m_sx_move(&P, s, n5 - 1, pl);
            r->result = pl;
        } else if (op == 4) {
            if (s > 1)
                return refuse(r, "The master has no mute");
            P.rmute = (uint8_t)(to ? P.rmute | 1u << s : P.rmute & ~(1u << s));
            arr_write(FD_NT + s, MX_LMUTE, to ? 1.0f : 0.0f);      /* (while the session is written into the arrangement: 515) */
        } else
            return refuse(r, "No such thing to do to that return or the master");
        if (op != 4 && !(k->flags & FD_CF_CONT))        /* (a mute is the mixer's, as a track's is: no step) */
            u_strips_keep(g_name ? g_name : op == 2 ? "EFFECT ORDER" : "EFFECT", s);
        touch_project();
        break;
    }
    case FC_RETURN_SET: {                               /* a step of undo, as a track's effect put in (docs/M0-AUDIT.md 234) */
        const int bus = k->a, kind = k->b;
        const char *why = 0;
        const int can = m_return_can(&P, bus, kind, &why);
        fd_inst was;
        if (!can)
            return refuse(r, why);
        if (can == 2)                                   /* it holds that already: left as it is, with its values and what rings in it */
            break;
        if (!room(cls(kind >= FD_RET_INS ? r_type_ins(kind - FD_RET_INS) : r_type(DT_DELAY + kind)) - (r_find(&P, -1, P.id_fx[bus], &was) ? cls(was.ty) : 0)))
            return refuse_code(r, FD_E_NO_ROOM, NO_ROOM);
        if (!(k->flags & FD_CF_CONT))
            u_push_strips(g_name ? g_name : "EFFECT", bus);
        m_return_set(&P, bus, kind);
        touch_project();
        break;
    }
    case FC_UNDO:
        if (k->b == 1 && (k->a || !u_newest_is("LOAD KIT", t)))     /* a kit tried: taken off only if nothing was kept since (docs/M0-AUDIT.md 133); else said, so the page says what was done (BETA-18-REVIEW-3 V4, 332) */
            return refuse_code(r, FD_E_KIT_STAYS, "The kit stays on: something was changed after it was put on");
        {   /* an undo or redo that reaches a new clip being recorded ends the recording first, cut to its bars (Q6, 385). A step kept while REC_CLIP
             * recorded into a clip puts back its content and keeps the clip's shape as it is now (`rshape`, 453); any other puts back the clip as kept */
            rec_end_on(k);                              /* (by the rule: 497) */
            for (i = 0; i < FD_NT + 3; i++) {           /* (whether the clip each plays was one, before: 517) */
                const fd_play *pl = i < FD_NT ? &Q.tr[i] : &Q.sx[i - FD_NT];
                g_uplay[i] = (uint8_t)(pl->clip >= 0 && pl->clip < FD_NCA && m_tclips(&P, i)[pl->clip].used);
            }
            memset(u_own_moved, 0, sizeof u_own_moved);
            r->result = (k->a ? u_redo() : u_undo()) != 0;
            if (r->result && u_was_looped)
                bars_loop_back();
            for (i = 0; i < FD_NT + 3; i++) {           /* (the timeline's own clips whose slot it gave back, or took again: 595) */
                int c2;
                for (c2 = FD_NC; u_own_moved[i] && c2 < FD_NCA; c2++)
                    if (u_own_moved[i] >> (c2 - FD_NC) & 1)
                        touch_clip(i, c2);
            }
            if (r->result && !k->a && u_rc_t >= 0 && u_rc_t < FD_NT) {     /* REC_CLIP's own step undone: the slot is as it was, nothing plays it or waits on it, and the
                                                                             * chosen clip is the one before, whatever the slot's used mark (395) */
                const int rt = u_rc_t, rcl = u_rc_c, s0 = u_rc_sel & (FD_NC - 1), now = P.t[rt].clip_sel;
                if (Q.tr[rt].queued == rcl)
                    Q.tr[rt].queued = -1;
                if (Q.tr[rt].clip == rcl)
                    q_stop_now(rt);
                if (P.t[rt].clip_sel == rcl && s0 != rcl) {
                    P.t[rt].clip_sel = (uint8_t)s0;
                    if (!P.t[rt].clip[s0].used)
                        P.t[rt].clip[s0].used = 1;      /* (a chosen clip is one of its clips: as row_chosen) */
                }
                if (P.t[rt].clip_sel != now)            /* .. and its redo gives back the chosen clip as the recording left it (F3, 501) */
                    u_sel_redo(rt, P.t[rt].clip_sel, now);
            }
        }
        marks_forget();
        for (i = 0; r->result && i < FD_NT; i++) if (u_sc_sel[i] >= 0) {     /* a clip moved to another track or deleted, undone or redone: the chosen clip as it was before it (as it
                                                                 * left it), where it is still as the step left it (the owner's answer 3; 498) */
            const int left = k->a ? u_sc_sel[i] : u_sc_sela[i], give = k->a ? u_sc_sela[i] : u_sc_sel[i];
            if (P.t[i].clip_sel == left && give >= 0 && give < FD_NC && give != left)
                P.t[i].clip_sel = (uint8_t)give, touch_track(i);
        }
        if (r->result && u_mv_t >= 0 && u_mv_t < FD_NT + 3) {     /* a clip moved within its track, undone or redone: its player and a wait on it follow it, at the same
                                                                     * step, no restart; never left on the slot it left (C2, docs/M0-AUDIT.md 380) */
            fd_play *const p = u_mv_t >= FD_NT ? &Q.sx[u_mv_t - FD_NT] : &Q.tr[u_mv_t];
            const int was = k->a ? u_mv_from : u_mv_to, now = k->a ? u_mv_to : u_mv_from;
            if (p->clip == was)
                p->clip = (int8_t)now;
            if (p->queued == was)
                p->queued = (int8_t)now;
            {   /* .. and the chosen clip: only what the move did to it is reversed (redone). As the move left it (as it was before it): back to as it was
                 * before (as the move left it); the moved clip chosen where it lies now: it follows the clip; else it stays (Q7, 386; 454) */
                uint8_t *const sel = u_mv_t >= FD_NT ? &P.ssel[u_mv_t - FD_NT] : &P.t[u_mv_t].clip_sel;
                const int left = k->a ? u_mv_sel : u_mv_sela, give = k->a ? u_mv_sela : u_mv_sel;
                if (left >= 0 && *sel == left && give >= 0 && give < FD_NC)
                    *sel = (uint8_t)give;
                else if (*sel == was)
                    *sel = (uint8_t)now;
            }
        }
        if (r->result) {
            int t2;
            for (t2 = 0; t2 < FD_NT; t2++)              /* a macro is not a step of undo: what it holds is put back where it now says (review A4) */
                m_mac_apply(&P, t2, -1);
            if (u_was_chain)                            /* a track's devices are as they were: nothing rings on from the ones that went, nor from its MIDI effects */
                q_hush(u_was_track), x_insert_reset(u_was_track), d_all_off(u_was_track);
            for (t2 = 0; t2 < FD_NT + 3; t2++) {       /* a launch waiting on a slot the undo or redo emptied waits no more, as after a move or a delete (H2, 501); and a
                                                           track (or strip) whose wait it dropped, or whose clip it emptied with nothing waiting, stops at its launch
                                                           time, as a delete's does (answer 4 for undo and redo: answer 15, 517) */
                fd_play *const pl = t2 < FD_NT ? &Q.tr[t2] : &Q.sx[t2 - FD_NT];
                const fd_clip *const cl2 = m_tclips(&P, t2);
                int dropped = 0;
                if (pl->queued >= 0 && pl->queued < FD_NCA && !cl2[pl->queued].used)
                    pl->queued = -1, dropped = 1;
                if (pl->queued == -1 && pl->clip >= 0 && (dropped || (pl->clip < FD_NCA && g_uplay[t2] && !cl2[pl->clip].used)))
                    launch_at(t2, -1, q_when(t2, -1));
                if (t2 >= FD_NT)
                    continue;
            }
            for (t2 = 0; t2 < FD_NT; t2++) {
                const int s2 = P.t[t2].clip_sel % FD_NC;
                if (!P.t[t2].clip[s2].used) {           /* .. and a chosen slot it emptied: chosen before the command (as the undo found it, for a redo), it stays
                                                           chosen, an empty clip (answer B); else the choice moves as a delete's (the owner's answer 3), and the other
                                                           way gives it back */
                    const int ns = u_sel_before(k->a, t2) == s2 ? s2 : clip_chosen_after(t2, s2);
                    clip_chosen_set(t2, s2, ns);
                    if (ns != s2) {
                        if (k->a)
                            u_mark_sel(t2, s2, ns);
                        else
                            u_sel_redo(t2, ns, s2);
                    }
                }
            }
            touch_all();
        }
        break;
    case FC_UNDO_MARK:
        mark(t, c);
        break;

    /* ---------------------------------------------------------------- a track and its devices */
    case FC_MIDI_DEV:                                   /* MIDI From's source or MIDI To's device: a name, or none for all of them */
        if (P.t[t].type == TY_AUDIO)
            return refuse(r, "An audio track has no notes to take in or send out");
        if (k->a == 1)
            q_hush(t);                                  /* (what sounds on the device it played ends there) */
        name_from(k->a == 1 ? P.t[t].mto : P.t[t].mfrom, FD_MIDI_DEV, blob, nblob);
        if (k->a == 1)
            q_mpe_new(t);
        touch_track(t);
        break;
    case FC_MIDI_CTL:
        if (k->a < 1 || k->a > 16)
            return refuse(r, "A channel is 1 to 16");
        P.ctlch = (uint8_t)k->a;
        touch_project();
        break;
    case FC_TRACK_NAME:
        name_from(P.t[t].name, sizeof P.t[t].name, blob, nblob);
        touch_track(t);
        break;
    case FC_TRACK_COLOUR:                               /* one of the eight, or its number's own (docs/ARRANGER-FEEDBACK-SPEC.md 2, 548) */
        if (k->a < -1 || k->a >= FD_NTCOL)
            return refuse(r, "No such colour");
        i = k->a < 0 || k->a == t ? 0 : 1 + k->a;
        r->result = k->a < 0 ? t : k->a;
        if (P.t[t].col == i)                            /* as it is: nothing done, no step kept */
            break;
        if (!(k->flags & FD_CF_CONT) || !u_newest_is("TRACK COLOUR", t))     /* (a knob's run through the colours is one step) */
            u_push_colour("TRACK COLOUR", t);
        P.t[t].col = (uint8_t)i;
        touch_track(t);
        break;
    case FC_DEVICE_NAME:                                /* (docs/M0-AUDIT.md 64) */
        if (P.t[t].type == TY_AUDIO)
            return refuse(r, "An audio track's player has no name of its own");
        if (blob && nblob > 0) {
            name_from(P.t[t].dname, sizeof P.t[t].dname, blob, nblob);
            bk_named(&P.t[t]);
        } else
            P.t[t].dname[0] = 0;
        touch_track(t);
        break;
    case FC_TRACK_MUTE:
    case FC_TRACK_SOLO:
        if (k->op == FC_TRACK_MUTE) {
            P.t[t].mute = (uint8_t)(k->a != 0);
            if (k->b != -2)                             /* written onto the timeline while the session is recorded into it */
                arr_write(t, MX_LMUTE, k->a ? 1.0f : 0.0f);
        }
        else
            P.t[t].solo = (uint8_t)(k->a != 0);
        (void)i;                                        /* (a track muted or not soloed plays on, let down at its fader: docs/M0-AUDIT.md 135) */
        touch_track(t);
        break;
    case FC_PAD_SELECT:
        if (P.t[t].pad_sel != (uint8_t)(k->a & (FD_NPAD - 1)))
            P.t[t].lay_sel = 0;                         /* another pad: its first layer is the one shown */
        P.t[t].pad_sel = (uint8_t)(k->a & (FD_NPAD - 1));
        touch_track(t);
        break;
    case FC_LAYER: {
        fd_track *tr = &P.t[t];
        const int pad = k->a, n = pad >= 0 && pad < FD_NPAD ? m_lay_n(tr, pad) : 0, s = n && k->b != 10 ? m_lay_slot(tr, pad, k->d) : -1;
        if (tr->type != TY_KIT)
            return refuse(r, "Only a kit's pads have layers");
        if (!n)
            return refuse(r, "No such pad");
        if (k->b == 0) {
            const int ns = m_lay_add(tr, pad);
            if (ns < 0)
                return refuse(r, ns == -1 ? "A pad holds eight layers, which is all it holds" : "This kit has no room for another layer");
            d_sample_none(t, ns);
            if (pad == (tr->pad_sel & (FD_NPAD - 1)))
                tr->lay_sel = (uint8_t)n;
            r->result = ns;
        } else if (k->b == 10) {                        /* the whole pad, d semitones off its pitch */
            const int vel = (int)((k->v == k->v ? k->v < 0 ? 0 : k->v > 1 ? 1 : k->v : 0) * 127.0f + 0.5f);
            if (vel > 0) q_pad_semis(t, pad, k->d, vel);       /* (recorded, while Record is on, as any pad is: docs/M0-AUDIT.md 92) */
            else q_pad(t, 36 + pad, 0);
            if (Q.rec && Q.playing && Q.tr[t].clip >= 0)
                touch_clip(t, Q.tr[t].clip);
            break;
        } else if (s < 0)
            return refuse(r, "That pad has no such layer");
        else if (k->b == 1) {
            q_hush(t);                                  /* nothing of what it held is left sounding */
            if (k->d == 0 && n > 1) {                   /* its first: the second comes into the pad's own place, and the place it had is let go */
                const int s1 = m_lay_slot(tr, pad, 1);
                m_slot_swap(&tr->slot[pad], &tr->slot[s1]);
                d_sample_swap(t, pad, s1);
                m_lay_del(tr, pad, 1);
                d_sample_none(t, s1);                   /* (the one shown stays the one shown: m_lay_del moved its number down with it) */
            } else if (k->d == 0) {                     /* its only one: the pad holds nothing, as a pad cleared; its routing stays */
                float strip[PS_NP];
                const uint32_t sid = tr->slot[pad].sid;
                memcpy(strip, tr->slot[pad].strip, sizeof strip);
                m_pad_clear(&tr->slot[pad]);
                memcpy(tr->slot[pad].strip, strip, sizeof strip), tr->slot[pad].sid = sid;
                d_sample_none(t, pad);
            } else {
                m_lay_del(tr, pad, k->d);
                d_sample_none(t, s);
            }
        } else if (k->b == 2) {
            tr->pad_sel = (uint8_t)pad, tr->lay_sel = (uint8_t)k->d;
        } else if (k->b == 11) {
            if (!(k->v == k->v))
                return refuse(r, "That is not a number");
            tr->slot[s].lay[LA_AFTER] = k->v < 0 ? 0 : k->v > 1 ? 1 : k->v;
        } else if (k->b >= 3 && k->b <= 8) {
            const int which = k->b - 3;
            if (!(k->v == k->v))
                return refuse(r, "That is not a number");
            tr->slot[s].lay[which] = which >= LA_MUTE ? (float)(k->v > 0.5f) : k->v < 0 ? 0 : k->v > 1 ? 1 : k->v;
            if (which == LA_LO && tr->slot[s].lay[LA_HI] < tr->slot[s].lay[LA_LO])      /* its range's ends never pass each other */
                tr->slot[s].lay[LA_HI] = tr->slot[s].lay[LA_LO];
            if (which == LA_HI && tr->slot[s].lay[LA_LO] > tr->slot[s].lay[LA_HI])
                tr->slot[s].lay[LA_LO] = tr->slot[s].lay[LA_HI];
        } else if (k->b == 9) {
            const int vel = (int)((k->v == k->v ? k->v < 0 ? 0 : k->v > 1 ? 1 : k->v : 0) * 127.0f + 0.5f);
            if (q_plays(t) && vel > 0)
                d_lay_hear(t, pad, k->d, vel);
            else if (vel == 0)
                d_note_off(t, 36 + pad);                /* let go: a sample that sounds while it is held ends */
            break;                                      /* (the performance's, not the project's) */
        } else
            return refuse(r, "No such change to a layer");
        touch_track(t);
        break;
    }
    case FC_PAD_STACK: {
        fd_track *tr = &P.t[t];
        const int a = k->a, b = k->b;
        int j, left = 0, na;
        if (tr->type != TY_KIT)
            return refuse(r, "Only a kit has pads");
        if (a < 0 || a >= FD_NPAD || b < 0 || b >= FD_NPAD)
            return refuse(r, "No such pad");
        if (a == b)
            return refuse(r, "A pad is not layered onto itself");
        if (m_pad_empty(&tr->slot[a]) && m_lay_n(tr, a) == 1)
            return refuse(r, "That pad holds nothing to add");
        na = m_lay_n(tr, a);
        for (j = 0; j < na; j++) {
            const int sa = m_lay_slot(tr, a, j);
            float *dup = !g_prep ? 0 : j == 0 ? g_prep->pcm : j - 1 < 7 ? g_prep->lpcm[j - 1] : 0;
            const int frames = !g_prep ? 0 : j == 0 ? g_prep->frames : j - 1 < 7 ? g_prep->lframes[j - 1] : 0;
            int sb;
            if (g_prep && j == 0)
                g_prep->pcm = 0;                        /* (the sampler's now, or let go) */
            else if (g_prep && j - 1 < 7)
                g_prep->lpcm[j - 1] = 0;
            if (m_pad_empty(&tr->slot[sa])) {           /* a layer that holds nothing is not brought over */
                if (dup)
                    d_trash(dup);
                continue;
            }
            if (m_pad_empty(&tr->slot[b]) && m_lay_n(tr, b) == 1)
                sb = b;                                 /* b held nothing: this is its first */
            else if ((sb = m_lay_add(tr, b)) < 0) {
                if (dup)
                    d_trash(dup);
                left++;
                continue;
            }
            memcpy(tr->slot[sb].path, tr->slot[sa].path, sizeof tr->slot[sb].path), memcpy(tr->slot[sb].p, tr->slot[sa].p, sizeof tr->slot[sb].p);
            memcpy(tr->slot[sb].d, tr->slot[sa].d, sizeof tr->slot[sb].d), memcpy(tr->slot[sb].lay, tr->slot[sa].lay, sizeof tr->slot[sb].lay);
            tr->slot[sb].src = tr->slot[sa].src, tr->slot[sb].id = 0;       /* a device of its own: m_ids_fix gives it its id */
            tr->slot[sb].eng = tr->slot[sa].eng, memcpy(tr->slot[sb].x, tr->slot[sa].x, sizeof tr->slot[sb].x);
            d_sample_copy(t, sa, sb, dup, frames);
            m_ids_fix(&P);
            m_map_copy(&P, t, tr->slot[sa].id, tr->slot[sb].id);
        }
        r->result = left;
        touch_track(t);
        break;
    }
    case FC_PAD_BAKE: {
        fd_track *tr = &P.t[t];
        const int pad = k->a;
        int free_pad = -1;
        if (k->b == 2) {                                /* the settle */
            int bt, bp, mode, n, dest;
            float *lent;
            if (d_bake(&bt, &bp, &mode, 0, &n) != 2)
                return refuse(r, "No baked pad waits to be put away");
            dest = d_bake_to();
            lent = d_bake_take();
            if (!g_prep || !g_prep->pcm || P.t[bt].type != TY_KIT) {
                d_trash(lent);
                return refuse(r, n > 64 ? "The baked sound could not be taken in" : "That pad made no sound to bake");
            }
            tr = &P.t[bt];
            q_hush(bt);                                 /* nothing of what it held is left sounding under what it holds now */
            if (dest >= 0) {                            /* to another pad (docs/M0-AUDIT.md 88): the first that holds nothing now; the pad struck stays as it is */
                float strip[PS_NP];
                int e;
                for (e = 0; e < FD_NPAD && !(m_pad_empty(&tr->slot[e]) && m_lay_n(tr, e) == 1); e++)
                    ;
                if (e == FD_NPAD) {
                    d_trash(lent);
                    return refuse(r, "No pad is free to take the baked sound");
                }
                memcpy(strip, tr->slot[bp].strip, sizeof strip);
                bp = e;
                pad_keep("BAKE", bt, bp);               /* (holding nothing: undo empties it again) */
                memcpy(tr->slot[bp].strip, strip, sizeof strip);      /* it goes the way the pad struck goes */
                tr->slot[bp].strip[PS_CHOKE] = 0;
            } else {                                    /* the pad as it was, layers and sounds, is kept for undo; the pad keeps its routing */
                float strip[PS_NP];
                const uint32_t sid = tr->slot[bp].sid;
                const uint32_t mu = tr->pmute & (1u << bp), so = tr->psolo & (1u << bp);
                memcpy(strip, tr->slot[bp].strip, sizeof strip);
                pad_keep("BAKE", bt, bp);               /* (it leaves the pad holding nothing, with no further layers) */
                memcpy(tr->slot[bp].strip, strip, sizeof strip), tr->slot[bp].sid = sid;
                tr->pmute |= mu, tr->psolo |= so;
            }
            tr->slot[bp].strip[PS_MODE] = PM_STACK;
            if (mode)                                   /* the effects are in the sound: it goes past them, and sends nothing */
                tr->slot[bp].strip[PS_ENTRY] = FD_NINS, tr->slot[bp].strip[PS_S1] = tr->slot[bp].strip[PS_S2] = 0;
            d_sample_set2(bt, bp, g_prep->pcm, g_prep->frames, g_prep->ch, FD_SR, g_prep->name);
            r->result = g_prep->frames;
            if (dest >= 0)
                tr->pad_sel = (uint8_t)bp, tr->lay_sel = 0;      /* the new pad is the chosen one */
            g_prep->pcm = 0;                            /* the sampler's now */
            if (g_prep->ref[0])                         /* stored with the project: the project names that file */
                snprintf(tr->slot[bp].path, sizeof tr->slot[bp].path, "%s", g_prep->ref);
            if (bp == (tr->pad_sel & (FD_NPAD - 1)))
                tr->lay_sel = 0;
            d_trash(lent);
            touch_track(bt);
            break;
        }
        if (k->b == 3) {
            if (d_bake(0, 0, 0, 0, 0) != 1)
                return refuse(r, "No pad is being baked");
            d_trash(d_bake_take());
            break;
        }
        if (tr->type != TY_KIT)
            return refuse(r, "Only a kit has pads");
        if (pad < 0 || pad >= FD_NPAD)
            return refuse(r, "No such pad");
        if (k->b != 0 && k->b != 1)
            return refuse(r, "No such way to bake");
        if (m_pad_empty(&tr->slot[pad]) && m_lay_n(tr, pad) == 1)
            return refuse(r, "That pad holds nothing to bake");
        if (d_bake(0, 0, 0, 0, 0))
            return refuse(r, "A pad is being baked already");
        if (k->b == 1 && Q.playing)
            return refuse(r, "Stop the transport first: Bake + FX writes down everything that sounds");
        if (k->b == 1 && !q_heard(t))
            return refuse(r, "That track is muted: nothing of it reaches the master");
        if (k->d & 512) {
            for (free_pad = 0; free_pad < FD_NPAD && !(m_pad_empty(&tr->slot[free_pad]) && m_lay_n(tr, free_pad) == 1); free_pad++)
                ;
            if (free_pad == FD_NPAD)
                return refuse(r, "No pad is free to take the baked sound");
        }
        if (!g_prep || !g_prep->pcm || !d_bake_start(t, pad, k->b, g_prep->pcm, g_prep->frames, g_prep->ch, (k->d & 255) ? k->d & 255 : 100,
                                                     k->v == k->v && k->v >= 0 ? (int)((k->v > 20 ? 20 : k->v) * FD_SR) : -1))
            return refuse(r, "There was no memory to bake into");
        g_prep->pcm = 0;                                /* the baker's now */
        if (free_pad >= 0)
            d_bake_dest(free_pad), r->result = free_pad;
        break;
    }
    case FC_SAMPLE_EDIT: {
        fd_track *tr = &P.t[t];
        const int slot = edit_place(k);
        fd_slot *sl;
        if (k->b != 0 && k->b != 1)
            return refuse(r, "No such change to a sound");
        if (tr->type == TY_AUDIO) {                     /* an audio clip's (docs/M0-AUDIT.md 121): the new sound in a place no clip names, and the clip plays that */
            int to = -1;
            const int from = audio_edit(k, &to);
            fd_clip *cl;
            if (from < 0)
                return refuse(r, "That clip holds no sound to change");
            if (to < 0)
                return refuse(r, "Every one of the track's sixteen sounds is in use: empty a clip first");
            if (!g_prep || !g_prep->pcm)
                return refuse(r, k->b ? "That sound is as loud as it can be already, or silent" : "The clip plays the whole of its sound already: there is nothing to trim");
            mark(t, c), touch_clip(t, c);                /* always a step of undo of its own, however it was sent */
            cl = &tr->clip[c];
            tr->slot[to] = tr->slot[from], tr->slot[to].id = 0;
            d_sample_set2(t, to, g_prep->pcm, g_prep->frames, g_prep->ch, FD_SR, g_prep->name);
            r->result = g_prep->frames;
            g_prep->pcm = 0;
            if (g_prep->ref[0])
                snprintf(tr->slot[to].path, sizeof tr->slot[to].path, "%s", g_prep->ref);
            cl->au = (uint8_t)(to + 1);
            if (k->b == 0)
                cl->as = 0, cl->ae = 1;
            touch_track(t);
            break;
        }
        if (slot < 0)
            return refuse(r, "Only a sampler's, a kit pad's or an ELASTICAT's sound can be changed so");
        sl = &tr->slot[slot];
        if (sl->src != SRC_SAMPLE || !d_sample_frames(t, slot))
            return refuse(r, "That place holds no sound to change");
        if (!g_prep || !g_prep->pcm)
            return refuse(r, k->b ? "That sound is as loud as it can be already, or silent" : ELASTI(t) ? "Its range is the whole sound already: there is nothing to trim" : "That sound starts at its start and ends at its end already: there is nothing to trim");
        if (ELASTI(t))                                  /* its range is kept with the sound, for undo (u_pad_swap) */
            sl->p[SM_START] = tr->synth[EL_RSTART], sl->p[SM_END] = tr->synth[EL_REND];
        slot_keep(k->b ? "NORMALIZE" : "TRIM", t, slot);
        if (k->b == 0 && ELASTI(t))                     /* an ELASTICAT: its range is the whole of the new sound; its loop's ends are reckoned inside the range and stay */
            tr->synth[EL_RSTART] = 0, tr->synth[EL_REND] = 1;
        if (k->b == 0)                                  /* its start and end are its whole length now (the loop's ends are reckoned between them, and so stay where they were) */
            sl->p[SM_START] = 0, sl->p[SM_END] = 1;
        d_sample_set2(t, slot, g_prep->pcm, g_prep->frames, g_prep->ch, FD_SR, g_prep->name);
        r->result = g_prep->frames;
        g_prep->pcm = 0;
        if (g_prep->ref[0])
            snprintf(sl->path, sizeof sl->path, "%s", g_prep->ref);
        touch_track(t);
        break;
    }
    case FC_AUDIO_SLICE: {
        const int to = k->a, pad = k->b;
        if (P.t[t].type != TY_AUDIO || !P.t[t].clip[c].au)
            return refuse(r, "Only an audio clip that holds a sound is sliced");
        if (to < 0 || to >= FD_NT || P.t[to].type != TY_KIT)
            return refuse(r, "The slices go onto a kit's pads: that track is not a kit");
        if (pad < 0 || pad >= FD_NPAD)
            return refuse(r, "No such pad");
        if (!g_prep || !g_prep->pcm)
            return refuse(r, "That slice holds no sound");
        m_pad_sample(&P.t[to].slot[pad]);
        d_sample_set2(to, pad, g_prep->pcm, g_prep->frames, g_prep->ch, FD_SR, g_prep->name);
        r->result = g_prep->frames;
        g_prep->pcm = 0;                                /* it is the pad's now */
        if (g_prep->ref[0])
            snprintf(P.t[to].slot[pad].path, sizeof P.t[to].slot[pad].path, "%s", g_prep->ref);
        touch_track(to);
        break;
    }
    case FC_EL_CUT: {
        fd_track *tr = &P.t[t];
        const int n = ELASTI(t) ? (int)(tr->synth[EL_SCOUNT] + 0.5f) : 0;
        if (!ELASTI(t))
            return refuse(r, "Only an ELASTICAT has slices");
        if (k->a < -1 || k->a >= FD_NCUT)
            return refuse(r, "No such slice");
        if (!(k->v == k->v))
            return refuse(r, "That is not a number");
        if (k->b == 1 || k->b == 2) {                   /* b 1: a new line at v, one more slice; b 2: line a taken out, one fewer. Every line is then where it lay */
            float pos[FD_NCUT + 1];
            int i, m = 0;
            if (k->b == 1 && (n >= FD_NCUT + 1 || n < 1))
                return refuse(r, "It has all the slices it can");
            if (k->b == 1 && !(k->v > 0.004f && k->v < 0.996f))
                return refuse(r, "A slice cannot be cut at the very end");
            if (k->b == 2 && (n < 2 || k->a < 0 || k->a + 1 >= n))
                return refuse(r, "No such slice");
            for (i = 1; i < n; i++) {
                const float u = el_cut_at(tr->cut, n, i);
                if (k->b == 2 && i - 1 == k->a)
                    continue;
                if (k->b == 1 && u > k->v - 0.004f && u < k->v + 0.004f)
                    return refuse(r, "A line is there already");
                if (k->b == 1 && m == i - 1 && u > k->v)
                    pos[m++] = k->v;
                pos[m++] = u;
            }
            if (k->b == 1 && m == n - 1)
                pos[m++] = k->v;
            memset(tr->cut, 0, sizeof tr->cut);
            for (i = 0; i < m && i < FD_NCUT; i++)
                tr->cut[i] = pos[i] < 0.001f ? 0.001f : pos[i] > 0.999f ? 0.999f : pos[i];
            tr->synth[EL_SCOUNT] = (float)(m + 1);
            r->result = m + 1;
        } else if (k->a < 0)
            memset(tr->cut, 0, sizeof tr->cut);
        else if (k->v <= 0)
            tr->cut[k->a] = 0;
        else {                                          /* kept a little inside the lines either side, wherever those lie */
            const float lo = el_cut_at(tr->cut, n, k->a) + 0.004f, hi = el_cut_at(tr->cut, n, k->a + 2) - 0.004f;
            if (k->a + 1 >= n)
                return refuse(r, "It has fewer slices than that");
            tr->cut[k->a] = hi <= lo ? (lo + hi) / 2 : k->v < lo ? lo : k->v > hi ? hi : k->v;
        }
        touch_track(t);
        break;
    }
    case FC_PAD_MUTE:
    case FC_PAD_SOLO: {
        uint32_t *m = k->op == FC_PAD_MUTE ? &P.t[t].pmute : &P.t[t].psolo;
        if (P.t[t].type != TY_KIT)
            return refuse(r, "Only a kit has pads");
        if (k->a < 0 || k->a >= FD_NPAD)
            return refuse(r, "No such pad");
        *m = k->b ? *m | 1u << k->a : *m & ~(1u << k->a);
        d_pad_hush(t);                                  /* whichever pads are not heard now hold no sound */
        touch_track(t);
        break;
    }
    case FC_EXPR:
        if (k->a <= XS_VEL || k->a >= XS_N)
            return refuse(r, "No such source");
        if (!(k->v == k->v))
            return refuse(r, "That is not a number");
        if (k->a == XS_BEND && k->b)                    /* the pads' left column (794) */
            md_bend_go(t, k->v, k->b < 0 ? (k->b < -1 ? (float)-k->b : 0) : (float)k->b, k->b < 0 ? BEND_FREE : BEND_PAD);
        else if (k->a == XS_PRESS && k->b > 0)          /* one key's, b its note plus one (807) */
            z_key_press(t, k->b - 1, (int)(k->v * 127.0f + 0.5f));
        else
            md_expr_set(t, k->a, k->v);
        break;
    case FC_MAP: {
        fd_mm *tr = m_mm(&P, t);                        /* (a track's, or a strip's: 248) */
        const int layer = k->b & 15, src = (k->b >> 4) & 63, what = k->b >> 10;
        const uint32_t inst = k->d > 0 || (t >= FD_NT && k->d != 0) ? (uint32_t)k->d : 0;     /* (a strip's MIX is named by SX_MIX_INST, past what is positive: 248) */
        const float v = k->v;
        int at = layer == ML_MOD ? mm_map_find_mod(tr, inst, k->a, src) : mm_map_find(tr, inst, k->a, layer);
        fd_inst in;
        if (what < 0 || what > 5 || k->b < 0)
            return refuse(r, "No such change to a mapping");
        if (!(v == v))
            return refuse(r, "That is not a number");
        if (what == 5) {                                /* a random source's reach, in every mapping of it on that device */
            if (layer != ML_RND || src >= FD_NRND)
                return refuse(r, "Only a random source reaches one way or both");
            for (i = 0; i < tr->nmap; i++)
                if (tr->map[i].inst == inst && tr->map[i].layer == ML_RND && tr->map[i].src == src)
                    tr->map[i].flags = (uint8_t)(v > 0.5f ? tr->map[i].flags | MF_BI : tr->map[i].flags & ~MF_BI);
            t < FD_NT ? touch_track(t) : touch_project();
            break;
        }
        const int unpress = t < FD_NT && layer == ML_EXP && at >= 0 && tr->map[at].src == XS_PRESS;     /* (809: taken away, or given to another of the hand's) */
        if (what == 0 && !(v > -0.01f && v < 0.01f)) {  /* how far: made if it was not there */
            const char *why = m_map_why(&P, t, inst, k->a, layer, src);
            const float a = v < -1 ? -1 : v > 1 ? 1 : v;
            if (why)                                    /* (a macro's reach: code 6, as a macro's hold, so the Move shows it as it did: 496) */
                return refuse_code(r, why == M_MAP_MAC_REACH ? FD_E_HELD_BY_MACRO : FD_E_REFUSED, why);
            if (unpress && src != XS_PRESS)
                g_unpress[t] = P.t[t].id_src;
            if (layer == ML_MAC && at >= 0 && !(tr->map[at].flags & MF_OFF))
                m_mac_let(t, at);                      /* (it may be going to another macro: it starts again from its MIN) */
            if ((at = m_map_put(&P, t, inst, k->a, layer, src)) < 0)
                return refuse(r, "This track has no room for another mapping");
            if (layer != ML_MAC)
                tr->map[at].a = a;
            else if (r_find(&P, t, inst, &in)) {        /* a macro: from where the value stands to that much further */
                const float now = in.p ? in.p[k->a] : dev_get(0, r_dv(&in), k->a);     /* (a strip's MIX: no row, 248) */
                const float lo = tr->map[at].flags & MF_OFF || tr->map[at].b == tr->map[at].a ? m_par_norm(dev_param(in.ty->dev, k->a), now) : tr->map[at].a, hi = lo + a;
                tr->map[at].a = lo, tr->map[at].b = hi < 0 ? 0 : hi > 1 ? 1 : hi;
            }
            tr->map[at].flags &= (uint8_t)~MF_OFF;
        } else {
            if (at < 0) {
                if (what == 0 || what == 4)             /* nothing there to take away: done */
                    break;
                return refuse(r, "No such mapping");
            }
            if (what == 0 || what == 4) {
                if (layer == ML_MAC && !(tr->map[at].flags & MF_OFF))
                    m_mac_let(t, at);
                if (unpress)
                    g_unpress[t] = P.t[t].id_src;
                mm_map_del(tr, at);
            } else if (what == 3) {
                if (layer == ML_MAC && v <= 0.5f && !(tr->map[at].flags & MF_OFF))
                    m_mac_let(t, at);
                tr->map[at].flags = (uint8_t)(v > 0.5f ? tr->map[at].flags & ~MF_OFF : tr->map[at].flags | MF_OFF);
            } else if (layer != ML_MAC)
                return refuse(r, "Only a macro's mapping has a MIN and a MAX");
            else if (what == 1)
                tr->map[at].a = v < 0 ? 0 : v > 1 ? 1 : v;
            else
                tr->map[at].b = v < 0 ? 0 : v > 1 ? 1 : v;
        }
        if (layer == ML_MAC)
            m_mac_apply(&P, t, -1);
        t < FD_NT ? touch_track(t) : touch_project();
        break;
    }
    case FC_MACRO: {
        fd_mm *tr = m_mm(&P, t);                        /* (a track's, or a strip's: 248) */
        if (t < FD_NT && P.t[t].type == TY_EMPTY)
            return refuse(r, "An empty track has no macros");
        if (k->a < 0 || k->a >= FD_NMAC)
            return refuse(r, "No such macro");
        if (k->b == 0) {
            if (!(k->v == k->v))
                return refuse(r, "That is not a number");
            if (k->a >= tr->nmac)
                return refuse(r, "No such macro");
            tr->mac[k->a] = k->v < 0 ? 0 : k->v > 1 ? 1 : k->v;
            m_mac_apply(&P, t, k->a);
        } else if (k->b == 1) {
            if (k->d < 2 || k->d > FD_NMAC || (k->d & 1))
                return refuse(r, "A track has an even number of macros, from 2 to 16");
            for (i = tr->nmap - 1; i >= 0; i--)         /* one no longer shown lets go of what it held */
                if (tr->map[i].layer == ML_MAC && tr->map[i].src >= k->d) {
                    if (!(tr->map[i].flags & MF_OFF))
                        m_mac_let(t, i);
                    mm_map_del(tr, i);
                }
            tr->nmac = (uint8_t)k->d;
        } else if (k->b == 2)
            name_from(tr->macname[k->a], sizeof tr->macname[0], blob, nblob);
        else if (k->b == 3) {                           /* CLEAR: the macro lets go of all it holds, each back at its MIN (review B6) */
            for (i = tr->nmap - 1; i >= 0; i--)
                if (tr->map[i].layer == ML_MAC && tr->map[i].src == k->a) {
                    if (!(tr->map[i].flags & MF_OFF))
                        m_mac_let(t, i);
                    mm_map_del(tr, i);
                }
        } else
            return refuse(r, "No such change to a macro");
        t < FD_NT ? touch_track(t) : touch_project();
        break;
    }
    case FC_PAD_CLEAR:
    case FC_PAD_SWAP:
    case FC_PAD_COPY: {
        fd_track *tr = &P.t[t];
        const int a = k->a, b = k->b;
        if (tr->type != TY_KIT)
            return refuse(r, "Only a kit has pads");
        if (a < 0 || a >= FD_NPAD || (k->op != FC_PAD_CLEAR && (b < 0 || b >= FD_NPAD)))
            return refuse(r, "No such pad");
        if (k->op != FC_PAD_CLEAR && a == b)
            break;
        q_hush(t);                                      /* nothing of what the pads held is left sounding under what they hold now */
        if (k->op == FC_PAD_CLEAR) {
            if (m_pad_empty(&tr->slot[a]) && m_lay_n(tr, a) < 2)
                break;                                  /* (nothing to let go, and no step of undo) */
            pad_keep("EMPTY PAD", t, a);                /* all it holds, its further layers and its mute and solo too, is kept for undo (docs/M0-AUDIT.md 87) */
        } else if (k->op == FC_PAD_SWAP) {
            u_pads_swap(t, a, b);
            u_push_swap("MOVE PAD", t, a, b);
        } else {
            if (m_pad_empty(&tr->slot[a]))
                return refuse(r, "That pad holds nothing to copy");
            pad_keep("COPY PAD", t, b);                 /* what b held, its further layers too, is kept for undo */
            tr->slot[b] = tr->slot[a];
            tr->slot[b].id = tr->slot[b].sid = 0;       /* devices of its own: m_ids_fix gives them their ids */
            d_sample_copy(t, a, b, g_prep ? g_prep->pcm : 0, g_prep ? g_prep->frames : 0);
            if (g_prep)
                g_prep->pcm = 0;                        /* (the sampler's now, or let go there) */
            {   /* a's further layers, each copied into a place of b's own while the kit has places left (docs/M0-AUDIT.md 82) */
                int j, left = 0;
                for (j = 1; j < m_lay_n(tr, a); j++) {
                    const int sa = m_lay_slot(tr, a, j), sb = m_lay_add(tr, b);
                    float *dup = g_prep && j - 1 < 7 ? g_prep->lpcm[j - 1] : 0;
                    if (g_prep && j - 1 < 7)
                        g_prep->lpcm[j - 1] = 0;        /* (the sampler's now, or let go) */
                    if (sb < 0) {
                        if (dup)
                            d_trash(dup);
                        left++;
                        continue;
                    }
                    tr->slot[sb] = tr->slot[sa], tr->slot[sb].id = 0, tr->slot[sb].of = (uint8_t)(b + 1);
                    d_sample_copy(t, sa, sb, dup, g_prep && j - 1 < 7 ? g_prep->lframes[j - 1] : 0);
                }
                r->result = left;                       /* how many of its layers found no place */
            }
            m_ids_fix(&P);                              /* .. now, so that the copy follows what the first follows */
            m_map_copy(&P, t, tr->slot[a].id, tr->slot[b].id), m_map_copy(&P, t, tr->slot[a].sid, tr->slot[b].sid);
            {
                int j;
                for (j = 1; j < m_lay_n(tr, a) && j < m_lay_n(tr, b); j++)
                    m_map_copy(&P, t, tr->slot[m_lay_slot(tr, a, j)].id, tr->slot[m_lay_slot(tr, b, j)].id);
            }
        }
        touch_track(t);
        break;
    }
    case FC_TRACK_CHOOSE:
        if (k->a < 0 || k->a >= FD_NT)
            return refuse(r, "No such track");
        P.trk = (uint8_t)k->a;
        touch_project();
        break;
    case FC_DEVICE_CHOOSE:
        if (k->a < 0 || k->a > FD_DEV_MACROS || (k->a == FD_DEV_MACROS && P.t[t].type == TY_EMPTY) || (k->a > 6 && k->a < 7 + FD_NMFX && k->a - 7 >= m_mfx_n(&P.t[t]))
            || (k->a >= 7 + FD_NMFX && k->a < FD_DEV_MACROS && k->a - 7 - FD_NMFX >= m_mod_n(&P.t[t])))      /* a modulator, by its slot */
            return refuse(r, "No such device");
        P.t[t].dev_sel = (uint8_t)k->a;
        touch_track(t);
        break;
    case FC_PARAM_SET: {
        fd_track *tr = &P.t[t];
        if (SXT(t)) {                                   /* a strip's clip's own value, as a track's chosen clip's (255) */
            const int s = t - FD_NT, ci = c >= 0 && c < FD_NCA ? c : P.ssel[s] % FD_NCA;     /* (an own clip, 16 to 79, too: 515, 519) */
            fd_clip *cl = SXCL(t, ci);
            const int iv = (int)lroundf(k->v);
            if (k->b >= 0 && k->d != 0) {               /* a lock on a step, by its device's id, as a track's (a step's locks pasted: 255) */
                const uint32_t in2 = (uint32_t)k->d;
                if (k->b >= FD_NS || !(k->v == k->v) || !m_sx_param(&P, s, in2, k->a))
                    return refuse(r, "No such value on that return or the master");
                edit(k, t, ci);
                if (!m_lock_set(cl, k->b, in2, k->a, m_lock_clamp(m_sx_param(&P, s, in2, k->a), k->v)))
                    return refuse(r, "That clip has no room for another lock");
                cl->used = 1;
                break;
            }
            edit(k, t, ci);
            if (k->a == CL_SPEED) cl->speed = (uint8_t)(iv < 0 ? 0 : iv > FD_NSPEED - 1 ? FD_NSPEED - 1 : iv);
            else if (k->a == CL_FEEL) cl->feel = (uint8_t)(iv != 0);
            else if (k->a == CL_DIR) cl->dir = (uint8_t)((iv < 0 ? 0 : iv) % DIR_N);
            else if (k->a == CL_LEN) cl->len = (uint16_t)(iv < 1 ? 1 : iv > FD_NS - m_clip_start(cl) ? FD_NS - m_clip_start(cl) : iv);
            cl->used = 1;
            m_clip_fit(cl);
            break;
        }
        const uint8_t pad0 = tr->pad_sel, clip0 = tr->clip_sel, lay0 = tr->lay_sel;
        const fd_dev *dev;
        const fd_param *p;
        uint32_t inst = k->d > 0 ? (uint32_t)k->d : 0;
        /* Record is on and the track's clip plays: the step a turned value is locked on (docs/M0-AUDIT.md 110). b -2: never */
        const int rs = k->b == -1 && c < 0 && Q.rec && Q.playing && Q.tr[t].clip >= 0 && Q.tr[t].clip < FD_NCA && !lanes_rec(t) && !q_own_gone(t) && tr->type != TY_AUDIO ? q_step(t) : -1;     /* (into the lanes: no lock, 518; nor into a slot no item plays any more, 687) */
        const int lc = rs >= 0 && rs < FD_NS ? Q.tr[t].clip : c, ls = rs >= 0 && rs < FD_NS ? rs : k->b, live = lc != c;
        int dv = k->dv, pad = k->pad, lay = pad >= 0 ? 0 : tr->lay_sel, ok = 1;     /* lay: which of the pad's layers it means: a pad said by its number means its first; with none said, the one shown */
        float v = k->v;
        {                                               /* a value one of the track's macros holds is the macro's to turn (docs/M0-AUDIT.md 80) */
            const uint32_t hid = inst ? inst : dv == DV_SOUND ? m_src_inst(tr, pad >= 0 ? pad & (FD_NPAD - 1) : m_cur_slot(tr))
                : DV_INS_SLOT(dv) >= 0 ? tr->id_ins[DV_INS_SLOT(dv)] : DV_MFX_SLOT(dv) >= 0 ? tr->id_mfx[DV_MFX_SLOT(dv)] : DV_MOD_SLOT(dv) >= 0 ? tr->id_mod[DV_MOD_SLOT(dv)] : dv == DV_MIX ? tr->id_mix : 0;
            if (hid && m_map_held(tr, hid, k->a))
                return refuse_code(r, FD_E_HELD_BY_MACRO, "A macro holds that value: turn the macro");
        }
        {                                               /* .. and one a strip's macros hold, the strip's (248) */
            const int ss = DV_RET_BUS(dv) >= 0 ? DV_RET_BUS(dv) : DV_SFX_S(dv) >= 0 ? DV_SFX_S(dv) : DV_SMIX_S(dv) >= 0 ? DV_SMIX_S(dv) : DV_SMOD_S(dv);
            const uint32_t sid = inst ? inst : DV_RET_BUS(dv) >= 0 ? P.id_fx[ss] : DV_SFX_S(dv) >= 0 ? P.xid[ss][DV_SFX_I(dv)] : DV_SMIX_S(dv) >= 0 ? SX_MIX_INST(ss)
                : DV_SMOD_S(dv) >= 0 ? P.sxm[ss].id_mod[DV_SMOD_I(dv)] : 0;
            int s3;
            for (s3 = 0; s3 < 3 && sid; s3++)
                if ((ss < 0 || ss == s3) && mm_map_held(&P.sxm[s3], sid, k->a))
                    return refuse_code(r, FD_E_HELD_BY_MACRO, "A macro holds that value: turn the macro");
        }
        if (inst) {                                     /* the device named by its id: found wherever it now sits */
            fd_inst in;
            if (!r_find(&P, t, inst, &in) && !r_find(&P, -1, inst, &in))
                return refuse(r, "That device is no longer there");
            dv = r_dv(&in), pad = in.role == RL_PAD ? in.at : in.role == RL_LAY ? m_slot_pad(tr, in.at) : -1;
            lay = in.role == RL_LAY ? m_slot_lay(tr, in.at) : in.role == RL_PAD ? 0 : lay;     /* (a pad's further layer is a device as its first is: found by its pad and which of the pad's it is) */
            if (in.role == RL_SRC && tr->type == TY_KIT)
                return refuse(r, "No such value on that device");
            if (in.role == RL_STRIP || (in.role == RL_SEQ && in.p)) {       /* a device that keeps its values itself: a pad's routing, TUMBLE's shape */
                const fd_param *q = dev_param(in.ty->dev, k->a);
                if (!q || q->id >= in.np)
                    return refuse(r, "No such value on that device");
                if (!(v == v))
                    return refuse(r, "That is not a number");
                v = q->kind == K_CONT ? (v < 0 ? 0 : v > 1 ? 1 : v) : floorf((v < q->min ? q->min : v > q->max ? q->max : v) + 0.5f);     /* (below nothing too: a pad's PITCH of -12 was kept as -11, 811) */
                if (lc >= 0 && lc < FD_NCA && ls >= 0 && ls < FD_NS && (q->flags & PF_LOCK) && in.ty->lock) {       /* a lock on that step: how a pad's layers share that step's hit (docs/M0-AUDIT.md 82) */
                    if (!live && rec_rule(k) == RR_REFUSE) {    /* a lock put by hand on a step of the clip being recorded into: refused (461), where a lock would really be written
                                                                   (466); by the rule (497) */
                        tr->pad_sel = pad0, tr->clip_sel = clip0, tr->lay_sel = lay0;
                        return refuse_code(r, FD_E_REC_BUSY, REC_BUSY);
                    }
                    edit(k, t, lc);
                    tr->clip[lc].used = 1;
                    if (!m_lock_set(&tr->clip[lc], ls, inst, k->a, v))
                        return refuse(r, "That clip has no room for another lock");
                    if (!live)
                        break;
                    if (m_lmode_get(&tr->clip[lc], inst, k->a) == LANE_TRIG)
                        m_lmode_set(&tr->clip[lc], inst, k->a, q->kind == K_CONT ? LANE_GLIDE : LANE_HOLD);
                    rl_hold(t, inst, k->a, in.p[q->id]);        /* recorded while it plays (docs/M0-AUDIT.md 111): heard at once, put back when the hand lets go */
                    in.p[q->id] = v;
                    touch_track(t);
                    r->result = 2;
                    break;
                }
                if (k->b == -1 && c < 0 && in.role == RL_STRIP)     /* a pad's routing, while knob moves go into the lanes: into its own, as any other value (518, 811) */
                    lane_take(t, inst, k->a, v, dv, k->a, in.p[q->id]);
                in.p[q->id] = v;
                touch_track(t);
                break;
            }
        }
        if (pad >= 0)                                   /* which pad it means, and which of its layers: said, not remembered. Set before the device is looked up */
            tr->pad_sel = (uint8_t)(pad & (FD_NPAD - 1)), tr->lay_sel = (uint8_t)(lay < 0 ? 0 : lay);
        dev = dev_of(t, dv);
        p = dev ? dev_param(dev, k->a) : 0;
        if (dv == DV_MIX && k->a == MX_BEND)            /* the lane BEND: a clip's, and only ever a step's (796) */
            p = &M_BEND_LANE;
        if (dv == DV_MIX && k->a == MX_BEND && (live || lc < 0 || lc >= FD_NCA || ls < 0 || ls >= FD_NS || !m_bends(tr)))
            ok = refuse(r, m_bends(tr) ? "The bend is kept on a clip's steps" : "That track does not bend");
        else if (dv == DV_PADS && (k->a == PD_BEND || k->a == PD_RANGE) && !m_bends(tr))     /* (793) */
            ok = refuse(r, tr->type == TY_KIT ? "A kit does not bend" : tr->type == TY_SYNTH ? "This device does not bend" : "No notes to bend on that track");
        else if (dv == DV_PADS && k->a == PD_RANGE && tr->type == TY_SYNTH && tr->engine == EN_JUNE && m_map_held(tr, tr->id_src, JU_BEND))
            return refuse_code(r, FD_E_HELD_BY_MACRO, "A macro holds that value: turn the macro");
        else if (dv == DV_MIX && k->a == MX_LMUTE)           /* the mixer's mute is no step lock (the owner: "Mutes should only be available as an arranger lane", 265) */
            ok = refuse(r, "No such value on that device");
        else if (!p)
            ok = refuse(r, "No such value on that device");
        else if (!(v == v))
            ok = refuse(r, "That is not a number");
        else {
            if (p->kind == K_CONT)                      /* kept inside what the value can be, whoever sent it */
                v = v < 0 ? 0 : v > 1 ? 1 : v;
            else
                v = v < p->min ? p->min : v > p->max ? p->max : v;
            if (lc >= 0 && lc < FD_NCA && ls >= 0 && ls < FD_NS && (p->flags & PF_LOCK) && (dv == DV_SOUND || DV_INS_SLOT(dv) >= 0 || DV_MFX_SLOT(dv) >= 0 || dv == DV_MIX)
                && !(dv == DV_MIX && live && Q.arec && !(P.afol >> t & 1))) {      /* (the mixer, while the session is written into the arrangement: onto the timeline, below, not into the clip) */
                if (!live && rec_rule(k) == RR_REFUSE) {        /* a lock put by hand on a step of the clip being recorded into: refused, here where a lock would be written; a
                                                                   value that cannot be locked sets the device's own value as ever; a knob turned and recorded is the recording's
                                                                   own (461, 466); by the rule (497) */
                    tr->pad_sel = pad0, tr->clip_sel = clip0, tr->lay_sel = lay0;
                    return refuse_code(r, FD_E_REC_BUSY, REC_BUSY);
                }
                if (!inst)                              /* a lock on that step, not the device's own value */
                    inst = dv == DV_SOUND ? m_src_inst(tr, m_cur_slot(tr)) : dv == DV_MIX ? tr->id_mix : DV_MFX_SLOT(dv) >= 0 ? tr->id_mfx[DV_MFX_SLOT(dv)] : tr->id_ins[DV_INS_SLOT(dv)];
                edit(k, t, lc);
                tr->clip[lc].used = 1;
                if (!m_lock_set(&tr->clip[lc], ls, inst, k->a, v))
                    ok = refuse(r, "That clip has no room for another lock");
                else if (live) {                        /* recorded as it is turned: heard now, and the device's own value comes back when the hand lets go */
                    if (m_lmode_get(&tr->clip[lc], inst, k->a) == LANE_TRIG && !m_own_steps(&P, t, inst, k->a))     /* a move written down plays by itself: in a line, or a value that moves in steps held (core.h, LANE_*) */
                        m_lmode_set(&tr->clip[lc], inst, k->a, p->kind == K_CONT ? LANE_GLIDE : LANE_HOLD);
                    rl_hold(t, inst, k->a, dev_get(t, dv, k->a));
                    dev_set(t, dv, k->a, v);
                    touch_track(t);
                    r->result = 2;
                }
            } else {
                const fd_cmd x = { k->op, k->flags, k->seq, k->t, k->c, (int16_t)dv, k->pad, k->a, -1, k->d, v };     /* (the device it found and the value as it
                                                                                                                 takes it, no lock: the rule's, 497) */
                const int rr = rec_rule(&x);
                if (rr == RR_REFUSE || rr == RR_NOTHING) {     /* the clip's own SPEED, FEEL, LENGTH or DIRECTION */
                    tr->pad_sel = pad0, tr->clip_sel = clip0, tr->lay_sel = lay0;
                    if (rr == RR_REFUSE)
                        return refuse_code(r, FD_E_REC_BUSY, REC_BUSY);     /* (461) */
                    break;                              /* (to the value it has: nothing is done, no step kept, 467) */
                }
                if (c >= 0 && c < (dv == DV_SOUND && tr->type == TY_AUDIO ? FD_NCA : FD_NC))     /* which clip it means (a timeline's own too, whose LOOP values are its own: 574) */
                    tr->clip_sel = (uint8_t)c;
                if (dv == DV_MIX && g_name && !(k->flags & FD_CF_CONT))     /* a pad held as a fader: its hold is a step of undo. A knob's turn, which names none, is not */
                    u_push_mix(g_name, t, k->a);
                if (dv == DV_PADS && (k->a == PD_LAYOUT || k->a == PD_BEND || k->a == PD_RANGE) && !(k->flags & FD_CF_CONT) && dev_get(t, dv, k->a) != v)
                    u_push_pads(g_name ? g_name : "PADS", t);   /* how its pads are laid out: a step of undo (793) */
                if (dv == DV_MIX && k->b == -1 && c < 0)        /* a move of its mixer, while the session is written into the arrangement: a point on the timeline */
                    arr_write(t, k->a, v);
                if (DV_SMIX_S(dv) >= 0 && k->b == -1 && c < 0 && sx_lane_of(DV_SMIX_S(dv), k->a) >= 0)    /* .. a strip's (515) */
                    arr_write(FD_NT + DV_SMIX_S(dv), sx_lane_of(DV_SMIX_S(dv), k->a), v);
                if (k->b == -1 && c < 0 && P.rlanes && Q.rec && Q.playing) {     /* knob moves into the lanes, of one that follows its arrangement (518) */
                    const int ss = DV_RET_BUS(dv) >= 0 ? DV_RET_BUS(dv) : DV_SFX_S(dv) >= 0 ? DV_SFX_S(dv) : DV_SMIX_S(dv);
                    const float lane_base = dev_get(t, dv, k->a);       /* (its value before the hand: put back at the let-go) */
                    if (ss >= 0)
                        lane_take(FD_NT + ss, DV_SMIX_S(dv) >= 0 ? 0 : DV_RET_BUS(dv) >= 0 ? P.id_fx[ss] : P.xid[ss][DV_SFX_I(dv)],
                                  DV_SMIX_S(dv) >= 0 ? sx_lane_of(ss, k->a) : k->a, v, dv, k->a, lane_base);
                    else if (dv == DV_SOUND || DV_INS_SLOT(dv) >= 0 || dv == DV_MIX)
                        lane_take(t, inst ? inst : dv == DV_SOUND ? m_src_inst(tr, m_cur_slot(tr)) : dv == DV_MIX ? 0 : tr->id_ins[DV_INS_SLOT(dv)], k->a, v, dv, k->a, lane_base);
                }
                if (dv == DV_SEQ && k->a >= CL_SPEED)
                    edit(k, t, tr->clip_sel), tr->clip[tr->clip_sel].used = 1;      /* the clip's own speed, feel, length, direction */
                else if ((dv >= DV_DELAY && dv <= DV_MASTER) || DV_RET_BUS(dv) >= 0 || DV_SFX_S(dv) >= 0 || DV_SMIX_S(dv) >= 0 || DV_SMOD_S(dv) >= 0)
                    touch_project();                    /* the returns and the master are the project's (their modulators too: BETA-18-REVIEW C1, 299) */
                else
                    touch_track(t);
                if (dv == DV_PADS)
                    touch_project();                    /* the key lives on the pads' page */
                if (dv == DV_SOUND && ELASTI(t) && k->a == EL_SCOUNT && (int)(v + 0.5f) != (int)(tr->synth[EL_SCOUNT] + 0.5f))
                    memset(tr->cut, 0, sizeof tr->cut); /* another count of slices cuts it evenly again: lines moved by hand were lines of the old count (docs/M0-AUDIT.md 116) */
                if (dv == DV_SOUND && tr->type == TY_SYNTH && tr->engine == EN_EVIL && k->a >= EV_PAL0 && k->a < EV_OSC0) {
                    static float was_depth[FD_NT][3];  /* EVIL GENIUS: DEPTH before a seed set it to 100 %, plus one (0: none) */
                    const int j = (k->a - EV_PAL0) / EVP_N, f = (k->a - EV_PAL0) % EVP_N, w = (int)(v + 0.5f), w0 = (int)(tr->synth[k->a] + 0.5f);
                    const int dep = EV_PAL(j, EVP_DEPTH);
                    if (f == EVP_DEPTH)
                        was_depth[t][j] = 0;            /* DEPTH set by hand: it is the player's now */
                    else if (f == EVP_WAVE && w == EVW_OWN && w0 != EVW_OWN && tr->sblob[j * EV_OWNN + EV_OLEN] == 0) {
                        int16_t own[EV_OWNN];           /* OWN chosen and never drawn: what was sounding is copied in to bend, and DEPTH goes to 100 % so it sounds the same (docs/DEVICES-PLAN.md 5.5) */
                        ev_own_seed(tr->synth, tr->sblob, j, own);
                        memcpy(tr->sblob + j * EV_OWNN, own, sizeof own);
                        was_depth[t][j] = tr->synth[dep] + 1.0f;
                        dev_set(t, dv, dep, 1.0f);
                    } else if (f == EVP_WAVE && w != EVW_OWN && w0 == EVW_OWN && was_depth[t][j] > 0) {
                        if (tr->synth[dep] == 1.0f)     /* WAVE turned on past OWN (a stepped knob passes it): its DEPTH back as it was */
                            dev_set(t, dv, dep, was_depth[t][j] - 1.0f);
                        was_depth[t][j] = 0;
                    }
                }
                if (DV_INS_SLOT(dv) >= 0 && tr->ins[DV_INS_SLOT(dv)] == IN_SCOPE && k->a == SC_SYNC && (v > 0.5f) != (tr->insp[DV_INS_SLOT(dv)][SC_SYNC] > 0.5f)) {
                    int16_t *b = tr->iblob[DV_INS_SLOT(dv)];  /* SCOPE's SYNC: TIME in ms and TIME as a part of a beat each keep their own last setting (10.12) */
                    const float now = tr->insp[DV_INS_SLOT(dv)][SC_TIME];
                    dev_set(t, dv, SC_TIME, (float)b[SCB_TIME2] / 30000.0f);
                    b[SCB_TIME2] = (int16_t)(now * 30000.0f + 0.5f);
                }
                if (dv == DV_SOUND && !g_putback && !(k->b == -1 && c < 0 && lanes_rec(t)))   /* (turned, and not into a lane: a step of a BRACKISH's own history, 756) */
                    bk_turn(t, k->a, v), rx_turn(t, k->a, v);
                if (dv == DV_SOUND && tr->type == TY_AUDIO)     /* (the clip's own: 574; and a step of undo, as its notes' are: 589) */
                    edit(k, t, tr->clip_sel % FD_NCA);
                dev_set(t, dv, k->a, v);
            }
        }
        tr->pad_sel = pad0, tr->clip_sel = clip0, tr->lay_sel = lay0;
        if (!ok)
            return 0;
        break;
    }
    case FC_INST_ACT:                                   /* (docs/M0-AUDIT.md 751) */
        if (rx_is(t)) {                                 /* a radio's: UNDO, NUDGE and DICE as a BRACKISH's; KEEP puts what is heard on one of its eight pads, RECALL brings it back (808) */
            static const char *const WHAT[] = { "NUDGE", "DICE", "UNDO SOUND", "KEEP", "KEPT SOUND" };
            rx_sound to;
            int did;
            if (k->a < RXA_NUDGE || k->a > RXA_RECALL)
                return refuse(r, "No such thing to do to it");
            if (k->a == RXA_DICE && k->b >= RX_SIDES)
                return refuse(r, "There are 1023 universes, 1 to 1023");
            if (k->a >= RXA_KEEP && k->b >= RX_NKEPT)
                return refuse(r, "It keeps eight, 0 to 7");
            if (k->a == RXA_NUDGE && k->b >= BK_SEEDS)
                return refuse(r, "A nudge is 0 to 999999");
            r->result = did = rx_change(t, k->a, k->b, &to);
            if (did <= 0)
                break;
            u_push_chain(WHAT[k->a - RXA_NUDGE], t);
            rx_change_to(t, k->a, did, &to);
            m_mac_apply(&P, t, -1);
            touch_track(t);
            break;
        }
        if (P.t[t].type != TY_SYNTH || P.t[t].engine != EN_BRACKISH)
            return refuse(r, "Only a BRACKISH and a BAD RECEPTION have dice to throw");
        if (k->a < BKA_NUDGE || k->a > BKA_KEEP)
            return refuse(r, "No such thing to do to it");
        if (k->b >= (k->a == BKA_DICE ? BK_SIDES : BK_SEEDS))
            return refuse(r, k->a == BKA_DICE ? "The dice have 1024 sides, 0 to 1023" : "A nudge is 0 to 999999");
        {                                               /* (756) */
            static const char *const WHAT[] = { "NUDGE", "DICE", "UNDO SOUND", "KEEP" };
            bk_sound to;
            const int did = bk_change(t, k->a, k->b, &to);
            r->result = did;
            if (did <= 0 && k->a != BKA_DICE)           /* (the dice have a side 0) */
                break;
            u_push_chain(WHAT[k->a - BKA_NUDGE], t);
            bk_change_to(t, k->a, &to);
            m_mac_apply(&P, t, -1);                     /* what the track's macros hold stays where they hold it (review A4) */
            touch_track(t);
        }
        break;
    case FC_LANE_MODE: {
        fd_clip *cl = SXCL(t, c);                       /* (a strip's too, 266) */
        if (k->b < 0 || k->b >= LANE_NWAY)
            return refuse(r, "No such way for a lane to play");
        if ((SXT(t) ? k->d == 0 : k->d <= 0) || k->a < 0 || k->a > 255)     /* (a strip's MIX is named 0xFFFFFF00 + s, a number below 0: 271) */
            return refuse(r, "Name the lane's device and its value");
        if (k->b != LANE_TRIG && m_own_steps(&P, t, (uint32_t)k->d, k->a))
            return refuse(r, M_OWN_STEPS);
        edit(k, t, c);
        if (!m_lmode_set(cl, (uint32_t)k->d, k->a, k->b))
            return refuse(r, "Sixteen lanes of that clip already play by themselves");
        r->result = cl->nlm;
        break;
    }
    case FC_PARAM_UNLOCK: {
        fd_clip *cl = SXCL(t, c);                       /* (a strip's too: its device always named, 266) */
        if (k->b < 0 || k->b >= FD_NS)
            return refuse(r, "No such step");
        const int named = SXT(t) ? k->d != 0 : k->d > 0;     /* (a strip's MIX is named 0xFFFFFF00 + s, which comes as a number below 0) */
        if (SXT(t) && k->a >= 0 && !named)
            return refuse(r, "Name the device whose lock goes");
        edit(k, t, c);
        if (k->a >= 0)                                  /* one lock: its device named, or else the track's sound */
            m_lock_del(cl, k->b, named ? (uint32_t)k->d : m_src_inst(&P.t[t], k->pad >= 0 ? k->pad & (FD_NPAD - 1) : m_cur_slot(&P.t[t])), k->a);
        else
            for (i = cl->nl - 1; i >= 0; i--)
                if (cl->l[i].step == k->b && (!named || cl->l[i].inst == (uint32_t)k->d))
                    m_lock_del(cl, k->b, cl->l[i].inst, cl->l[i].param);
        break;
    }
    case FC_ENGINE:
        if (P.t[t].type != TY_SYNTH)
            return refuse(r, "Only a synth track has engines");
        if (!room(cls(r_type_engine(k->a)) - cls(r_type_engine(P.t[t].engine))))
            return refuse_code(r, FD_E_NO_ROOM, NO_ROOM);
        d_all_off(t);
        chain_keep("INSTRUMENT", t, own_sounds(t, k->a, 0));
        if (k->a == EN_BRACKISH)
            bk_keep(t);                                 /* (one of its own presets: a step of its own history too, 756) */
        if (k->a == EN_BADREC)
            rx_keep(t), rx_own(t);
        {
            const int was = P.t[t].engine;
            m_engine_set(&P.t[t], k->a, k->b);
            m_engine_layout(&P.t[t], was);              /* (STRUM's pads: its strings and chords) */
        }
        P.t[t].dname[0] = 0;                            /* one of the engine's own sounds: it goes by that sound's name */
        touch_track(t);
        break;
    case FC_MIDI_FX: {                                  /* a track's MIDI effects (docs/DEVICES-PLAN.md 1.1) */
        fd_track *tr = &P.t[t];
        const int n = m_mfx_n(tr), b = k->b, d = k->d;
        if (tr->type == TY_AUDIO)
            return refuse(r, "An audio track has no notes for a MIDI effect");
        if ((k->a == 0 && d > 0) || k->a == 1) {
            if (d <= MZ_NONE || !r_type_mfx(d))
                return refuse(r, "No such MIDI effect");
            if ((k->a == 1 || b < 0 || b >= n) && n >= FD_NMFX)
                return refuse(r, "That track has four MIDI effects, which is all it holds");
            if (!room(cls(r_type_mfx(d)) - (k->a == 0 && b >= 0 && b < n ? cls(r_type_mfx(tr->mfx[b])) : 0)))      /* (the engine's own cost nothing; one from outside may: 806) */
                return refuse_code(r, FD_E_NO_ROOM, NO_ROOM);
        }
        if ((k->a >= 2 || (k->a == 0 && d <= 0)) && (b < 0 || b >= n))
            return refuse(r, "No MIDI effect there");
        switch (k->a) {
        case 0:
            u_push_chain("MIDI EFFECT", t);
            if (d <= 0) m_mfx_del(tr, b);
            else if (b < 0 || b >= n) r->result = m_mfx_add(tr, -1, d);
            else if (tr->mfx[b] != d) m_mfx_set(tr, b, d);
            break;
        case 1:
            u_push_chain("MIDI EFFECT", t);
            r->result = m_mfx_add(tr, b, d);
            break;
        case 2:
            if (d < 0 || d >= n)
                return refuse(r, "No place there");
            u_push_chain("MIDI EFFECT ORDER", t);
            m_mfx_move(tr, b, d);
            break;
        case 3:
            if (d && (tr->moff >> b & 1) && !room(cls(r_type_mfx(tr->mfx[b]))))
                return refuse_code(r, FD_E_NO_ROOM, NO_ROOM);
            tr->moff = (uint8_t)(d ? tr->moff & ~(1u << b) : tr->moff | (1u << b));
            break;
        case 4:
            if (tr->mfx[b] != MZ_MONITOR)
                return refuse(r, "That is not a MONITOR");
            z_monitor_clear(t, b);
            return 1;
        default:
            return refuse(r, "No such change");
        }
        if (tr->dev_sel > 6 && tr->dev_sel != FD_DEV_MACROS && tr->dev_sel - 7 >= m_mfx_n(tr))
            tr->dev_sel = (uint8_t)(m_mod_n(tr) ? 7 + FD_NMFX + m_mod_n(tr) - 1 : 6);     /* the chosen one is gone: the last modulator, or MIX before them */
        q_hush(t);                                      /* what the zone put out ends, and it begins again */
        touch_track(t);
        break;
    }
    case FC_MOD: {                                      /* a track's modulators (docs/DEVICES-PLAN.md 1.2) */
        fd_mm *tr = m_mm(&P, t);                        /* (a track's, or a strip's: 248) */
        const int n = mm_mod_n(tr), b = k->b, d = k->d;
        if ((k->a == 0 && d > 0) || k->a == 1) {
            if (d <= MO_NONE || d >= MO_N)
                return refuse(r, "No such modulator");
            if ((k->a == 1 || b < 0 || b >= n) && n >= FD_NMOD)
                return refuse(r, "That track has eight modulators, which is all it holds");
        }
        if ((k->a >= 2 || (k->a == 0 && d <= 0)) && (b < 0 || b >= n))
            return refuse(r, "No modulator there");
        switch (k->a) {
        case 0:
            t < FD_NT ? u_push_chain("MODULATOR", t) : u_push_strips("MODULATOR", t - FD_NT);
            if (d <= 0) mm_mod_del(tr, b);
            else if (b < 0 || b >= n) r->result = mm_mod_add(tr, -1, d);
            else if (tr->mod[b] != d) {
                const int was = b;
                mm_mod_del(tr, b), r->result = mm_mod_add(tr, was, d);   /* another kind is another device: what followed the old one goes */
            }
            break;
        case 1:
            t < FD_NT ? u_push_chain("MODULATOR", t) : u_push_strips("MODULATOR", t - FD_NT);
            r->result = mm_mod_add(tr, b, d);
            break;
        case 2:
            if (d < 0 || d >= n)
                return refuse(r, "No slot there");
            t < FD_NT ? u_push_chain("MODULATOR ORDER", t) : u_push_strips("MODULATOR ORDER", t - FD_NT);
            mm_mod_move(tr, b, d);
            break;
        case 3:
            tr->modoff = (uint8_t)(d ? tr->modoff & ~(1u << b) : tr->modoff | (1u << b));
            break;
        default:
            return refuse(r, "No such change");
        }
        m_ids_fix(&P);
        if (t < FD_NT && P.t[t].dev_sel >= 7 + FD_NMFX && P.t[t].dev_sel != FD_DEV_MACROS && P.t[t].dev_sel - 7 - FD_NMFX >= mm_mod_n(tr))
            P.t[t].dev_sel = (uint8_t)(mm_mod_n(tr) ? 7 + FD_NMFX + mm_mod_n(tr) - 1 : 6);     /* the chosen one is gone: the last modulator, or MIX before them */
        t < FD_NT ? touch_track(t) : touch_project();
        break;
    }
    case FC_QT_SEQ: {                                   /* QUARTET's REST, TIE and RATCHET (docs/DEVICES-PLAN.md 9.12) */
        fd_track *tr = &P.t[t];
        const int si = (((int)lroundf(tr->synth[QT_AOCT]) - 1) % 3 + 3) % 3 * 4 + (((int)lroundf(tr->synth[QT_ASEQ]) - 1) % 4 + 4) % 4;
        if (tr->type != TY_SYNTH || tr->engine != EN_QUARTET)
            return refuse(r, "That track does not play QUARTET");
        if (k->a < 1 || k->a > 3)
            return refuse(r, "REST, TIE or RATCHET: 1, 2 or 3");
        qt_rec_put(tr, si, 0, 0, 0, k->a == 1 ? QR_REST : k->a == 2 ? QR_TIE : QR_RATCHET);
        r->result = tr->qlen[si];
        touch_track(t);
        break;
    }
    case FC_ZONE: {                                     /* ZONES' zones (docs/DEVICES-PLAN.md 4) */
        fd_track *tr = &P.t[t];
        const int b = k->b, d = k->d, n = tr->nzone;
        const int zones = tr->type == TY_SYNTH && tr->engine == EN_ZONES;
        if (k->a == 6 ? !(tr->type == TY_SYNTH && tr->engine == EN_MULTI) : !zones)
            return refuse(r, k->a == 6 ? "Only a MULTI opens as ZONES" : "That track is not ZONES");
        if ((k->a == 0 || k->a == 2 || k->a == 4 || k->a == 5) && (b < 0 || b >= n))
            return refuse(r, "No zone there");
        if ((k->a == 1 || k->a == 4) && n >= FD_NZONE)
            return refuse(r, "ZONES holds 64 zones, which is all it has");
        if (k->a == 0 && (d < 0 || d >= ZF_N))
            return refuse(r, "No such number in a zone");
        if (k->a == 3 && (b < 0 || b >= FD_NZGRP || d < 0 || d >= ZG_N))
            return refuse(r, "No such group setting");
        if (k->a < 0 || k->a > 6)
            return refuse(r, "No such change");
        if (k->a == 1 && nblob >= (int)sizeof tr->slot[0].path)        /* (cut, it would name another file: review C7) */
            return refuse(r, "That sound's name is too long: a zone keeps 159 letters of it");
        if (k->a != 5 && !((k->a == 0 || k->a == 3) && (k->flags & FD_CF_CONT)))  /* a drag goes on as one step; a zone added or taken out is one each */
            u_push_chain(k->a == 1 ? "ADD ZONE" : k->a == 2 ? "REMOVE ZONE" : k->a == 4 ? "DUPLICATE ZONE" : k->a == 6 ? "OPEN AS ZONES" : "ZONE", t);
        switch (k->a) {
        case 0: {
            float *z = tr->zone[b];
            z[d] = m_zone_clamp(d, k->v);
            if (d == ZF_LO && z[ZF_HI] < z[ZF_LO]) z[ZF_HI] = z[ZF_LO];      /* a range keeps its ends in order: the other end goes with it */
            if (d == ZF_HI && z[ZF_LO] > z[ZF_HI]) z[ZF_LO] = z[ZF_HI];
            if (d == ZF_VLO && z[ZF_VHI] < z[ZF_VLO]) z[ZF_VHI] = z[ZF_VLO];
            if (d == ZF_VHI && z[ZF_VLO] > z[ZF_VHI]) z[ZF_VLO] = z[ZF_VHI];
            r->result = (int32_t)z[d];
            break;
        }
        case 1: {
            char name[160];
            const int lo = b < 0 ? 60 : b > 127 ? 127 : b, hi = d < lo ? lo : d > 127 ? 127 : d;
            name_from(name, sizeof name, blob, nblob);
            m_zone_default(tr->zone[n], lo, hi, lo);
            memset(&tr->slot[n], 0, sizeof tr->slot[n]);
            snprintf(tr->slot[n].path, sizeof tr->slot[n].path, "%s", name);
            tr->nzone = (uint8_t)(n + 1), tr->zsel = (uint8_t)n;
            r->result = n;
            break;
        }
        case 2:
            memmove(&tr->zone[b], &tr->zone[b + 1], sizeof tr->zone[0] * (size_t)(n - 1 - b));
            memmove(&tr->slot[b], &tr->slot[b + 1], sizeof tr->slot[0] * (size_t)(n - 1 - b));
            memset(&tr->zone[n - 1], 0, sizeof tr->zone[0]), memset(&tr->slot[n - 1], 0, sizeof tr->slot[0]);
            tr->nzone = (uint8_t)(n - 1);
            if (tr->zsel > b)                           /* (the chosen one stays chosen when one below it goes, second reader 147) */
                tr->zsel--;
            if (tr->zsel >= tr->nzone)
                tr->zsel = (uint8_t)(tr->nzone ? tr->nzone - 1 : 0);
            break;
        case 3:
            tr->zgrp[b][d] = d == ZG_TRIG ? (float)(int)(k->v < 0 ? 0 : k->v > ZT_N - 1 ? ZT_N - 1 : k->v + 0.5f)
                           : d == ZG_XFADE ? (k->v < 0 ? 0 : k->v > 1 ? 1 : k->v) : (k->v < 0 ? 0 : k->v > 10 ? 10 : k->v);
            break;
        case 4:
            memcpy(tr->zone[n], tr->zone[b], sizeof tr->zone[0]), tr->slot[n] = tr->slot[b];
            tr->nzone = (uint8_t)(n + 1), tr->zsel = (uint8_t)n;
            r->result = n;
            break;
        case 5:
            tr->zsel = (uint8_t)b;
            break;
        case 6: {
            char ref[160], dir[160];
            float z[FD_NZONE][ZF_N];
            char (*nm)[160] = malloc(sizeof(char[FD_NZONE][160]));
            int i, got = 0;
            if (!nm)
                return refuse(r, "There is no memory for it");
            snprintf(ref, sizeof ref, "%s", tr->slot[0].path);
            snprintf(dir, sizeof dir, "%s", ref);
            if (!strncmp(ref, "page:", 5))              /* an instrument kept in the page: its sounds named under it, where the page looks for them (zoneData) */
                snprintf(dir, sizeof dir, "%.150s/", ref);
            else if (strrchr(dir, '/')) strrchr(dir, '/')[1] = 0;
            else dir[0] = 0;
            int kind, way[3] = { 0, 0, 0 };
            float was[FD_NSYNV];
            for (i = 0; got < FD_NZONE && (kind = mu_region(t, i, z[got], nm[got], sizeof nm[got])) > 0; i++) {
                z[got][ZF_GRP] = kind == 2 ? 1 : kind == 3 ? 2 : 0;    /* a round robin's regions take their turns in group 2, random ones in group 3 (review C5) */
                way[kind - 1] = 1, got++;
            }
            if (!got) {
                free(nm);
                return refuse(r, "That MULTI has no regions read yet");
            }
            d_all_off(t);
            memcpy(was, tr->synth, sizeof was);
            m_engine_set(tr, EN_ZONES, 0);
            {   /* MULTI's values that ZONES has as well, as they were: it sounds as it did (review C5). RELEASE is not
                 * one: MULTI's leans on each region's own, ZONES's is a time */
                const fd_dev *a = dev_engine(EN_MULTI), *b = dev_engine(EN_ZONES);
                for (i = 0; i < b->npar; i++) {
                    const fd_param *q = &b->par[i], *o = dev_param(a, q->id);
                    if (!o || o->kind != q->kind || (q->kind == K_CONT && (o->min != q->min || o->max != q->max || o->curve != q->curve)))
                        continue;
                    tr->synth[q->id] = q->kind == K_CONT ? was[q->id] : was[q->id] < q->min ? q->min : was[q->id] > q->max ? q->max : was[q->id];
                }
            }
            if (way[1]) tr->zgrp[1][ZG_TRIG] = ZT_RR;
            if (way[2]) tr->zgrp[2][ZG_TRIG] = ZT_RAND;
            for (i = 0; i < got; i++) {
                memcpy(tr->zone[i], z[i], sizeof z[i]);
                memset(&tr->slot[i], 0, sizeof tr->slot[i]);
                snprintf(tr->slot[i].path, sizeof tr->slot[i].path, "%s%s", nm[i][0] == '/' ? "" : dir, nm[i]);
            }
            free(nm);
            tr->nzone = (uint8_t)got, tr->zsel = 0, tr->dname[0] = 0;
            r->result = got;
            break;
        }
        }
        touch_track(t);
        break;
    }
    case FC_DEV_BLOB: {                                 /* (cmd.h's room for a preset's is FD_MBLOB) */
        _Static_assert(sizeof g_prep->pblob == sizeof(int16_t) * FD_MBLOB, "a preset's data has a MIDI effect's room");                                 /* a MIDI effect's data beside its values (docs/DEVICES-PLAN.md 1.1.2) */
        if (DV_SFX_S(k->dv) >= 0 || DV_RET_BUS(k->dv) >= 0) {      /* a strip's place (EQ 8's bands on a return or the master: docs/M0-AUDIT.md 232) */
            const int st = DV_SFX_S(k->dv) >= 0 ? DV_SFX_S(k->dv) : DV_RET_BUS(k->dv), pl = DV_SFX_S(k->dv) >= 0 ? DV_SFX_I(k->dv) : 0;
            const fd_devtype *y = pl < m_sx_n(&P, st) ? r_type_ins(m_sx_kind(&P, st, pl)) : 0;
            if (!y || !y->blob)
                return refuse(r, "That device keeps no data beside its values");
            if (k->a < 0 || k->a >= y->blob)
                return refuse(r, "No such number in its data");
            if (!(k->flags & FD_CF_CONT) && m_sx_kind(&P, st, pl) != IN_SCOPE)     /* the first of a gesture a step of undo, as a track's (SCOPE's OPTIONS folded is how it is looked at: no step); 234 */
                u_push_strips(g_name ? g_name : "EQ", st);
            m_sx_blob(&P, st, pl)[k->a] = (int16_t)(k->b < -32768 ? -32768 : k->b > 32767 ? 32767 : k->b);
            r->result = m_sx_blob(&P, st, pl)[k->a];
            touch_project();
            break;
        }
        fd_track *tr = &P.t[t];
        const int s = DV_MFX_SLOT(k->dv), is = DV_INS_SLOT(k->dv);
        const fd_devtype *y = k->dv == DV_SOUND ? (tr->type == TY_SYNTH ? r_type_engine(tr->engine) : 0) : is >= 0 ? (tr->ins[is] != IN_NONE ? r_type_ins(tr->ins[is]) : 0)
                            : s >= 0 && s < m_mfx_n(tr) ? r_type_mfx(tr->mfx[s]) : 0;
        if (!y || !y->blob)
            return refuse(r, "That device keeps no data beside its values");
        if (k->a < 0 || k->a >= y->blob)
            return refuse(r, "No such number in its data");
        if (k->dv == DV_SOUND) {                        /* an instrument's (STRUM's edited shapes): the first of a gesture a step of undo */
            if (!(k->flags & FD_CF_CONT))
                u_push_chain(g_name ? g_name : "SHAPE", t);
            tr->sblob[k->a] = (int16_t)(k->b < -32768 ? -32768 : k->b > 32767 ? 32767 : k->b);
            r->result = tr->sblob[k->a];
            touch_track(t);
            break;
        }
        if (is >= 0) {                                  /* an effect's (EQ 8's bands and switches): the first of a gesture a step of undo. SCOPE's
                                                         * OPTIONS tab folded or open is how it is looked at: no step (10.11) */
            if (!(k->flags & FD_CF_CONT) && tr->ins[is] != IN_SCOPE)
                u_push_chain(g_name ? g_name : "EQ", t);
            tr->iblob[is][k->a] = (int16_t)(k->b < -32768 ? -32768 : k->b > 32767 ? 32767 : k->b);
            r->result = tr->iblob[is][k->a];
            touch_track(t);
            break;
        }
        if (!(k->flags & FD_CF_CONT) && !(tr->mfx[s] == MZ_RAKE && k->a < 4))     /* (a RAKE's first four are the hand spinning it, midifx.c's RB_*: no step of undo) */
            u_push_chain(g_name ? g_name : "PATTERN", t);
        tr->mblob[s][k->a] = (int16_t)(k->b < -32768 ? -32768 : k->b > 32767 ? 32767 : k->b);
        r->result = tr->mblob[s][k->a];
        touch_track(t);
        break;
    }
    case FC_INSERT_SET:                                 /* (refused before the step of undo is kept: 813) */
        if (k->b > IN_NONE && !r_type_ins(k->b))
            return refuse(r, "No such effect to put there");
        if (k->b > IN_NONE && k->a >= m_insert_n(&P.t[t]) && m_insert_n(&P.t[t]) >= FD_NINS)
            return refuse(r, "That track has four effects, which is all it holds");
        if (k->b > IN_NONE && !room(cls(r_type_ins(k->b)) - (k->a >= 0 && k->a < m_insert_n(&P.t[t]) ? cls(r_type_ins(P.t[t].ins[k->a])) : 0)))
            return refuse_code(r, FD_E_NO_ROOM, NO_ROOM);
        u_push_chain("EFFECT", t);
        if (k->b <= IN_NONE)
            m_insert_del(&P.t[t], k->a);
        else if (k->a >= m_insert_n(&P.t[t]))
            m_insert_add(&P.t[t], -1, k->b);
        else
            m_insert_set(&P.t[t], k->a, k->b);
        x_insert_reset(t);
        touch_track(t);
        break;
    case FC_INSERT_ADD:                                 /* (kind 0 adds nothing: an empty step of undo, as ever) */
        if (k->b != IN_NONE && (k->b < 0 || !r_type_ins(k->b)))
            return refuse(r, "No such effect to put there");
        if (k->b > IN_NONE && m_insert_n(&P.t[t]) >= FD_NINS)
            return refuse(r, "That track has four effects, which is all it holds");
        if (!room(cls(r_type_ins(k->b))))
            return refuse_code(r, FD_E_NO_ROOM, NO_ROOM);
        u_push_chain("EFFECT", t);
        r->result = m_insert_add(&P.t[t], k->a, k->b);
        x_insert_reset(t);
        touch_track(t);
        break;
    case FC_INSERT_MOVE:
        u_push_chain("EFFECT ORDER", t);
        m_insert_move(&P.t[t], k->a, k->b);
        x_insert_reset(t);
        touch_track(t);
        break;
    case FC_DEVICE_POWER: {
        if (k->a < 0 || k->a >= 2 + FD_NINS)
            return refuse(r, "No such device");
        const int bit = k->a == 0 ? OFF_SEQ : k->a == 1 ? OFF_SOUND : OFF_INS << (k->a - 2);
        if (k->b && (P.t[t].off & bit) && k->a >= 1     /* switched on again: it costs again */
            && !room(k->a == 1 ? (P.t[t].type == TY_SYNTH ? cls(r_type_engine(P.t[t].engine)) : 5) : cls(r_type_ins(P.t[t].ins[k->a - 2]))))
            return refuse_code(r, FD_E_NO_ROOM, NO_ROOM);
        P.t[t].off = (uint8_t)(k->b ? P.t[t].off & ~bit : P.t[t].off | bit);
        if (!k->b && k->a < 2)
            q_hush(t);                                  /* its notes end, and none it had waiting starts */
        touch_track(t);
        break;
    }
    case FC_SEQ_TYPE: {
        const int seq = k->a;
        if (seq < 0 || seq >= SQ_N || seq == SQ_AUDIO)
            return refuse(r, "No such sequencer");
        if (P.t[t].type == TY_AUDIO)
            return refuse(r, "An audio track has no sequencer: its clips are sound");
        if (seq == SQ_LANES && P.t[t].type != TY_KIT)
            return refuse(r, "LANES is a kit's sequencer");
        if (seq != P.t[t].seq) {                        /* another sequencer is another device */
            rec_end_on(k);                              /* (it starts the playing clip again: a recording into it ends first, B2, 392) */
            u_push_chain("SEQUENCER", t);
            q_hush(t);                                  /* nothing of the old one rings on */
            if (P.t[t].type == TY_KIT && (seq == SQ_LANES) != (P.t[t].seq == SQ_LANES)) {     /* a kit between STEP and LANES: one set a step, or a pad's own (docs/mockups/lanes/NOTES.md) */
                int c2;
                u_join_kit_values();                    /* one undo takes back the values copied too (the owner, audit 183) */
                for (c2 = 0; c2 < FD_NCA; c2++)
                    if (P.t[t].clip[c2].used) {
                        if (seq == SQ_LANES)
                            m_trig_to_notes(&P.t[t].clip[c2]);
                        else
                            m_notes_to_trig(&P.t[t].clip[c2]);
                        touch_clip(t, c2);
                    }
            }
            P.t[t].seq = (uint8_t)seq, P.t[t].id_seq = 0;
            q_restart(t);                               /* the new one takes up the playing clip from its start */
        }
        touch_track(t);
        break;
    }
    case FC_PAD_SOURCE: {
        const char *why = "";
        int at;
        fd_slot *s;
        if (P.t[t].type != TY_KIT)
            return refuse(r, "Only a kit has pads to put a device on");
        if (k->b == SRC_EXT && !r_padable(k->d))
            return refuse(r, "That is not an instrument that can be a pad's sound");
        if (k->b == SRC_EXT) {                          /* (what it costs past what the place holds now: a kit's pad a quarter of a device) */
            const fd_slot *o = k->a >= 0 && k->a < FD_NSLOT ? &P.t[t].slot[k->a] : 0;      /* (one more layer: nothing yet) */
            const int old = !o ? 0 : o->src == SRC_EXT ? rm_class_cost(r_type_engine(o->eng)->cost, 1) : rm_class_cost(r_type(o->src == SRC_DRUM ? DT_DRUM : DT_PADSMP)->cost, 1);
            if (!room(rm_class_cost(r_type_engine(k->d)->cost, 1) - old))
                return refuse_code(r, FD_E_NO_ROOM, NO_ROOM);
        }
        if ((at = kit_place(t, k->a, &why)) < 0)        /* a pad, a layer's place, or one more layer on a pad (docs/M0-AUDIT.md 82) */
            return refuse(r, why);
        place_keep(k, k->b == SRC_DRUM ? "DRUM SYNTH" : k->b == SRC_EXT ? dev_engine(k->d)->name : "SAMPLE", t, at);
        s = &P.t[t].slot[at];
        if (k->b == SRC_EXT) {                          /* an instrument from outside (device.h, FD_DEV_PAD): d is its engine's number */
            if (s->src != SRC_EXT || s->eng != k->d)
                d_sample_none(t, at);                   /* (the sound the place held is not its) */
            m_pad_ext(s, k->d);
        } else if (k->b == SRC_DRUM) {
            m_drum_preset(s, k->d);
            if (at >= FD_NPAD)
                d_sample_none(t, at);                   /* (a place that held a sound holds none now) */
        } else {
            m_pad_sample(s);
            d_sample_builtin(t, at, m_slot_pad(&P.t[t], at) & 15);
        }
        touch_track(t);
        r->result = at;
        break;
    }
    case FC_TRACK_TYPE: {
        int ts;
        if (k->a < 0 || k->a >= TY_N)
            return refuse(r, "No such kind of track");
        if (k->a == TY_SYNTH && k->b > 0 && (!r_is_engine(k->b - 1) || !room(cls(r_type_engine(k->b - 1)))))
            return r_is_engine(k->b - 1) ? refuse_code(r, FD_E_NO_ROOM, NO_ROOM) : refuse(r, "No such instrument");
        if (k->a != P.t[t].type) {
            rec_end_on(k);                              /* (383) */
            q_hush(t);
            u_track_devices_gone(t);                    /* the journal's steps of the devices it had do nothing now; its clips' stay */
            for (ts = 0; ts < NTSN && TSNS[ts].used; ts++)
                ;
            if (ts == NTSN) {                           /* as many kept as there is room for: the earliest is let go */
                u_type_oldest_gone();
                for (ts = 0; ts < NTSN - 1 && TSNS[ts].used; ts++)
                    ;
                u_type_drop(ts);
            }
#define TSN TSNS[ts]
            TSN.used = 1, TSN.t = t, TSN.trk = P.t[t], TSN.mask = TSN.miss = 0, TSN.places = 0;
            for (i = k->a == TY_KIT || k->a == TY_SAMPLER || k->a == TY_EMPTY ? 0 : FD_NPAD; i < FD_NSLOT; i++) {      /* the sounds about to be replaced are kept aside with it */
                TSN.miss |= (uint64_t)(d_slot_missing(t, i) != 0) << i;
                d_sample_out(t, i, &TSN.smp[i]);
                TSN.mask |= (uint64_t)1 << i;
            }
            m_track_type(&P.t[t], t, k->a);
            if (k->a == TY_SYNTH && k->b > 0)           /* a synth, and which: the instrument added to an empty track (STRUM brings its own pad layout) */
                m_engine_set(&P.t[t], k->b - 1, 0), m_engine_layout(&P.t[t], -1);
            for (i = 0; i < FD_NPAD && k->a == TY_EMPTY; i++)   /* no instrument: its sounds are let go */
                d_sample_none(t, i);
            for (i = 0; i < FD_NPAD && (k->a == TY_KIT || k->a == TY_SAMPLER); i++) {
                if (i < 16) d_sample_builtin(t, i, k->a == TY_KIT ? i : 16);
                else d_sample_none(t, i);
            }
            for (i = FD_NPAD; i < FD_NSLOT; i++)        /* no pad has further layers now: their sounds are let go */
                d_sample_none(t, i);
            if (k->a == TY_AUDIO)                       /* it has no notes to send anywhere, and none are sent to it */
                P.t[t].evs = 0, P.t[t].mo = 0, P.t[t].mi = 0, P.t[t].mfrom[0] = P.t[t].mto[0] = 0;
            for (i = 0; i < FD_NT && k->a == TY_AUDIO; i++)
                if (P.t[i].evs >> t & 1)
                    P.t[i].evs &= (uint8_t)~(1u << t), touch_track(i);
            u_push_type(P.t[t].type == TY_EMPTY ? "REMOVE DEVICE" : TSN.trk.type == TY_EMPTY ? "ADD DEVICE" : "TRACK TYPE", t, ts);    /* a step of undo: the track as it was, with its devices and its sounds */
#undef TSN
            memset(g_markh[t], 0, sizeof g_markh[t]);
            q_restart(t);
        }
        touch_track(t);
        break;
    }
    case FC_PAD_BUILTIN: {
        const char *why = "";
        const int slot = P.t[t].type == TY_SAMPLER ? 0 : P.t[t].type == TY_KIT ? kit_place(t, k->a, &why) : SPLACE(t, k->a);     /* a sampler holds one sound; a kit: a pad, a layer's place, or one more layer */
        if (P.t[t].type == TY_SYNTH && !SOUNDS(t))
            return refuse(r, "A synth track has no pads");
        if (slot < 0)
            return refuse(r, why);
        if (RADIO(t) && k->b >= 16) {                   /* a radio's station plays its track again: a step of its own, so that the sound it had can be had back (808). d 1: the track is given back after sounds that were only tried, which are a step already */
            if (!P.t[t].sblob[RXB_KEPT + slot])
                return refuse(r, "That station plays its track already");
            if (k->d != 1 || !u_place_newest(t, slot))
                P.t[t].slot[slot].p[SM_START] = (float)P.t[t].sblob[RXB_KEPT + slot], slot_keep("LIVE STATION", t, slot);
        } else
            place_keep(k, "SOUND", t, slot);
        m_pad_sample(&P.t[t].slot[slot]);
        d_sample_builtin(t, slot, k->b < 0 ? 0 : k->b > 16 ? 16 : k->b);
        if (RADIO(t))
            P.t[t].sblob[RXB_KEPT + slot] = (int16_t)(k->b >= 16 ? 0 : rx_kept_code(d_sample_frames(t, slot), (float)d_sample_rate(t, slot), P.bpm));
        r->result = slot;
        touch_track(t);
        break;
    }
    case FC_PAD_SAMPLE: {
        const char *why = "";
        int slot;
        if (P.t[t].type == TY_SYNTH && !SOUNDS(t))
            return refuse(r, "A synth track has no pads");
        if (!g_prep || !g_prep->pcm)                    /* its memory was taken and filled before it came here */
            return refuse(r, "That sound could not be taken in");
        slot = P.t[t].type == TY_SAMPLER ? 0 : P.t[t].type == TY_KIT ? kit_place(t, k->a, &why) : SPLACE(t, k->a);
        if (slot < 0)
            return refuse(r, why);
        if (RADIO(t) && !(k->flags & FD_CF_BACK) && !radio_room(t, slot, g_prep->frames, g_prep->ch, r))
            return 0;
        r->result = slot;
        place_keep(k, "SOUND", t, slot);
        if (RADIO(t) && !(k->flags & FD_CF_BACK))       /* a radio's station (808): how long it is, at the tempo there is now. (One put back is as long as the project says) */
            P.t[t].sblob[RXB_KEPT + slot] = (int16_t)rx_kept_code(g_prep->frames, k->b >= 8000 && k->b <= 192000 ? (float)k->b : FD_SR, P.bpm);
        m_pad_sample(&P.t[t].slot[slot]);
        d_sample_set2(t, slot, g_prep->pcm, g_prep->frames, g_prep->ch, k->b >= 8000 && k->b <= 192000 ? (float)k->b : FD_SR, g_prep->name);   /* b: the frames' own rate, if not the engine's */
        g_prep->pcm = 0;                                /* it is the sampler's now */
        if (g_prep->ref[0])                             /* the host stored it with the project: the project names that file */
            snprintf(P.t[t].slot[slot].path, sizeof P.t[t].slot[slot].path, "%s", g_prep->ref);
        touch_track(t);
        break;
    }

    case FC_PAD_FILE: {
        const char *why = "";
        int slot;
        if (P.t[t].type == TY_SYNTH && P.t[t].engine == EN_MULTI) {      /* MULTI: the instrument it plays (docs/M0-AUDIT.md 101). The host reads it afterwards */
            char nm[sizeof P.t[t].slot[0].path], *base, *dot;
            if (!blob || nblob < 1 || nblob >= (int)sizeof nm)
                return refuse(r, "That is not an instrument's name");
            name_from(nm, sizeof nm, blob, nblob);
            if (!mu_is_file(nm))
                return refuse(r, "MULTI plays an SFZ file or a DecentSampler preset");
            d_all_off(t);
            u_push_chain("INSTRUMENT", t);
            memcpy(P.t[t].slot[0].path, nm, sizeof nm);
            base = strrchr(nm, '/'), base = base ? base + 1 : nm;
            if (!strncmp(base, "page:", 5))             /* one a page holds for its own engine: named without where it is kept */
                base += 5;
            if ((dot = strrchr(base, '.')))
                *dot = 0;
            snprintf(P.t[t].dname, sizeof P.t[t].dname, "%.11s", base);
            r->result = 0;
            touch_track(t);
            break;
        }
        if (P.t[t].type == TY_SYNTH && !SOUNDS(t))
            return refuse(r, "A synth track has no pads");
        if (!blob || nblob < 1 || nblob >= (int)sizeof P.t[t].slot[0].path)
            return refuse(r, "That is not a sound's name");
        slot = P.t[t].type == TY_SAMPLER ? 0 : P.t[t].type == TY_KIT ? kit_place(t, k->a, &why) : SPLACE(t, k->a);
        if (slot < 0)
            return refuse(r, why);
        if (RADIO(t) && nblob > 8 && !strncmp(blob, "builtin:", 8)) {       /* a radio's station (808) with one of the engine's own sounds: nothing is read */
            char nm[16];
            const int own = (name_from(nm, sizeof nm, blob, nblob), atoi(nm + 8));
            if (own < 0 || own >= FD_NBUILTIN - 1)      /* (the last is what a place that holds nothing says) */
                return refuse(r, "There is no such sound");
            r->result = slot;
            place_keep(k, "SOUND", t, slot);
            m_pad_sample(&P.t[t].slot[slot]);
            d_sample_builtin(t, slot, own);
            name_from(P.t[t].slot[slot].path, sizeof P.t[t].slot[slot].path, nm, (int)strlen(nm));
            P.t[t].sblob[RXB_KEPT + slot] = (int16_t)(rx_kept_is(k->b) ? k->b : rx_kept_code(d_sample_frames(t, slot), (float)d_sample_rate(t, slot), P.bpm));
            touch_track(t);
            break;
        }
        if (RADIO(t)) {                                 /* .. or with a file's: it was read already */
            if (!g_prep || !g_prep->pcm)
                return refuse(r, "That sound could not be read");
            if (!radio_room(t, slot, g_prep->frames, g_prep->ch, r))
                return 0;
            r->result = slot;
            place_keep(k, "SOUND", t, slot);
            m_pad_sample(&P.t[t].slot[slot]);
            P.t[t].sblob[RXB_KEPT + slot] = (int16_t)(rx_kept_is(k->b) ? k->b : rx_kept_code(g_prep->frames, g_prep->rate, P.bpm));     /* (b: what the sound had when it was there last, put back) */
            d_sample_set2(t, slot, g_prep->pcm, g_prep->frames, g_prep->ch, g_prep->rate, g_prep->name), g_prep->pcm = 0;
            name_from(P.t[t].slot[slot].path, sizeof P.t[t].slot[slot].path, blob, nblob);
            touch_track(t);
            break;
        }
        r->result = slot;
        place_keep(k, "SOUND", t, slot);
        m_pad_sample(&P.t[t].slot[slot]);
        name_from(P.t[t].slot[slot].path, sizeof P.t[t].slot[slot].path, blob, nblob);
        touch_track(t);
        fd_host_slot_sound(t, slot);                    /* its sound, from what it names: the host finds it, or marks it missing */
        break;
    }

    /* ---------------------------------------------------------------- a clip */
    case FC_NOTE_TOGGLE: {
        fd_clip *cl = SXCL(t, c);                       /* (a strip's too, as the page sends it: 266) */
        const fd_track *tk = SXTR(t);
        int idx[FD_CHORD], n, gone = 0;
        if (k->a < 0 || k->a >= FD_NS)
            return refuse(r, "No such step");
        edit(k, t, c);
        n = m_step_notes(cl, k->a, idx);
        for (i = 0; i < n && !gone; i++)
            if (cl->n[idx[i]].pitch == k->b)
                m_note_del(cl, idx[i]), gone = 1;
        if (gone) {
            /* A step taken off goes whole, its values and its locks with it: it is not a switch that keeps them for
             * the next press (the owner's, docs/M0-AUDIT.md 171). A chord's other notes keep the step. On a kit the
             * pad's own locks go with its note; the step's values, which are every pad's there, go with the last
             * thing on it: another pad's note, or another pad's lock, keeps them */
            int left = m_step_notes(cl, k->a, 0);
            if (tk->type == TY_KIT) {
                const int pad = k->b >= 36 && k->b < 36 + FD_NPAD ? k->b - 36 : -2;
                for (i = cl->nl - 1; i >= 0; i--) {
                    int of;
                    if (cl->l[i].step != k->a)
                        continue;
                    of = m_inst_pad(&P.t[t], cl->l[i].inst);
                    if (of == pad) {
                        memmove(&cl->l[i], &cl->l[i + 1], (size_t)(cl->nl - i - 1) * sizeof cl->l[0]);
                        cl->nl--;
                    } else if (of >= 0)
                        left++;
                }
            }
            if (!left)
                m_step_clear(cl, k->a);
            break;
        }
        cl->used = 1;
        {                                               /* the step's own values, drawn while it had no note (core.h, fd_trig): on a kit, of a step with nothing on it */
            const fd_trig *g = &cl->t[k->a];
            const int own = tk->type != TY_KIT || !n;
            m_note_new(tk, cl, k->a, k->b, own && g->gvel ? g->gvel : 100, own && g->glen ? g->glen : tk->deflen, own ? g->gmicro : 0);
        }
        if (!Q.playing && !SXT(t))                      /* (a strip's step plays no note to hear) */
            q_audition(t, cl, k->a, P.t[t].type == TY_KIT ? k->b : -1);     /* on a kit the note put there, not its step's other pads */
        break;
    }
    case FC_NOTE_SET: {
        fd_clip *cl = &P.t[t].clip[c];
        const int len = (int)k->v;
        int idx[FD_CHORD], n;
        if (k->a < 0 || k->a >= FD_NS)
            return refuse(r, "No such step");
        edit(k, t, c);
        n = m_step_notes(cl, k->a, idx);
        for (i = 0; i < n; i++)
            if (k->b < 0 || cl->n[idx[i]].pitch == k->b) {
                if (k->d >= 0)
                    cl->n[idx[i]].vel = (uint8_t)(k->d < 1 ? 1 : k->d > 127 ? 127 : k->d);
                if (len >= 0)
                    cl->n[idx[i]].len = (uint16_t)((len < 1 ? 1 : len > FD_NS ? FD_NS : len) * FD_SUB);
            }
        break;
    }
    case FC_TRIG_SET: {
        fd_clip *cl = SXCL(t, c);                       /* (a strip's too: 255) */
        fd_trig *g = &cl->t[k->a & (FD_NS - 1)];
        const int v = k->d;
        if (k->a < 0 || k->a >= FD_NS || k->b < 0 || k->b > 6)
            return refuse(r, "No such step or trig value");
        if (k->b <= 2 && m_lanes_own(SXTR(t)) && m_pad_note(cl, k->a, k->pad >= 0 ? k->pad & (FD_NPAD - 1) : P.t[t].pad_sel) >= 0) {     /* a kit under LANES: the chosen pad's own, on its note there (docs/mockups/lanes/NOTES.md); no note of the pad there: the step's own, which a note put there takes (docs/M0-AUDIT.md 156) */
            edit(k, t, c);
            const int pd = k->pad >= 0 ? k->pad & (FD_NPAD - 1) : P.t[t].pad_sel;      /* (pad: that pad's, else the chosen pad's) */
            for (i = 0; i < cl->nn; i++) {
                fd_note *n = &cl->n[i];
                if (n->step != k->a || n->pitch != 36 + pd)
                    continue;
                if (k->b == 0) n->nch = (uint8_t)(100 - (v < 1 ? 1 : v > 100 ? 100 : v));
                else if (k->b == 1) n->cond = (uint8_t)(v < 0 ? 0 : v >= FD_NCOND ? FD_NCOND - 1 : v);
                else n->nrt = (uint8_t)((v < 1 ? 1 : v > 8 ? 8 : v) - 1);
            }
            cl->used = 1;
            break;
        }
        edit(k, t, c);
        switch (k->b) {
        case 0: g->chance = (uint8_t)(v < 1 ? 1 : v > 100 ? 100 : v); break;
        case 1: g->cond = (uint8_t)(v < 0 ? 0 : v >= FD_NCOND ? FD_NCOND - 1 : v); break;
        case 2: g->ratch = (uint8_t)(v < 1 ? 1 : v > 8 ? 8 : v); break;
        case 3: g->func = (uint8_t)(v < 0 ? 0 : v >= FN_N ? FN_N - 1 : v); break;
        case 5: g->flags = (uint8_t)(v ? g->flags | TF_SLIDE : g->flags & ~TF_SLIDE); break;
        case 6: g->flags = (uint8_t)(v ? g->flags | TF_MUTE : g->flags & ~TF_MUTE); break;
        default: g->amt = (int8_t)(v < -32 ? -32 : v > 32 ? 32 : v); break;
        }
        cl->used = 1;
        break;
    }
    case FC_NOTE_PUT: {
        fd_clip *cl = SXCL(t, c);
        fd_track *const tk = SXTR(t);                   /* (a strip's: a plain synth track's defaults, 255) */
        const int len = (int)k->v, there = k->a >= 0 && k->a < FD_NS ? m_step_notes(cl, k->a, 0) : 0;
        int has = 0;
        if (k->a < 0 || k->a >= FD_NS || k->b < 0 || k->b > 127)
            return refuse(r, "No such step or pitch");
        for (i = 0; i < cl->nn; i++)
            has |= cl->n[i].step == k->a && cl->n[i].pitch == k->b;
        if (!has && (cl->nn >= FD_NN || there >= FD_CHORD))
            return refuse(r, "That step holds all the notes it can");
        edit(k, t, c);
        {
            fd_trig *g = &cl->t[k->a], was = *g, fresh;
            const int own = tk->type != TY_KIT || !there;
            m_trig_default(&fresh);
            if (!there && !m_step_locks(cl, k->a) && was.chance == fresh.chance && was.cond == fresh.cond && was.ratch == fresh.ratch
                && was.func == fresh.func && was.amt == fresh.amt && was.flags == fresh.flags) {     /* (a trig value set on the empty step is the step's: kept) */
                *g = tk->deftrig;
                g->gvel = was.gvel, g->gmicro = was.gmicro, g->glen = was.glen;
            }
            m_note_new(tk, cl, k->a, k->b, own && g->gvel ? g->gvel : k->d < 1 ? 1 : k->d > 127 ? 127 : k->d,
                       own && g->glen ? g->glen : len > 0 ? len : tk->deflen, own ? g->gmicro : 0);
        }
        cl->used = 1;
        break;
    }
    case FC_NOTE_DEL: {
        fd_clip *cl = SXCL(t, c);                       /* (a strip's too: 255) */
        if (k->a >= FD_NS)
            return refuse(r, "No such step");
        edit(k, t, c);
        for (i = cl->nn - 1; i >= 0; i--)
            if ((k->a < 0 || cl->n[i].step == k->a) && (k->b < 0 || cl->n[i].pitch == k->b))
                m_note_del(cl, i);
        break;
    }
    case FC_NOTE_EDIT: {
        fd_clip *cl = SXCL(t, c);                       /* (a strip's too: 255) */
        const int v = (int)(k->v < 0 ? k->v - 0.5f : k->v + 0.5f);
        fd_note *n = 0;
        if (!(k->v == k->v))
            return refuse(r, "That is not a number");
        if (k->b == -1) {                               /* the step's own value, on a step with no note: a ghost step (core.h, fd_trig) */
            fd_trig *g;
            if (k->a < 0 || k->a >= FD_NS || (k->d != 0 && k->d != 1 && k->d != 3))
                return refuse(r, "No such step, or no such value of a step with no note");
            edit(k, t, c);
            g = &cl->t[k->a];
            if (k->d == 0)
                g->gvel = (uint8_t)(v < 1 ? 0 : v > 127 ? 127 : v);
            else if (k->d == 1)
                g->glen = (uint16_t)(v < 1 ? 0 : v > FD_NS * FD_SUB ? FD_NS * FD_SUB : v);
            else
                g->gmicro = (int8_t)(v < -23 ? -23 : v > 23 ? 23 : v);
            cl->used = 1;
            break;
        }
        for (i = 0; i < cl->nn && !n; i++)              /* the first of that pitch on that step: there is one, but for two notes moved onto each other */
            if (cl->n[i].step == k->a && cl->n[i].pitch == k->b)
                n = &cl->n[i];
        if (!n || k->d < 0 || k->d > 4)
            return refuse(r, "No such note, or no such value of a note");
        if (k->d == 4) {                                /* where it starts, its end staying where it is (docs/M0-AUDIT.md 56) */
            const int end = n->step * FD_SUB + n->micro + n->len, pos = v < 0 ? 0 : v, ns = (pos + 6) / FD_SUB;
            if (pos >= end)
                return refuse(r, "A note starts before it ends");
            if (ns >= FD_NS)
                return refuse(r, "No such step");
            if (ns != n->step) {
                for (i = 0; i < cl->nn; i++)
                    if (&cl->n[i] != n && cl->n[i].step == ns && cl->n[i].pitch == n->pitch)
                        return refuse(r, "A note of that pitch is on that step already");
                if (m_step_notes(cl, ns, 0) >= FD_CHORD)
                    return refuse(r, "That step holds all the notes it can");
            }
            edit(k, t, c);
            if (ns != n->step && !m_step_notes(cl, ns, 0) && !m_step_locks(cl, ns))
                cl->t[ns] = cl->t[n->step];
            n->step = (uint8_t)ns, n->micro = (int8_t)(pos - ns * FD_SUB), n->len = (uint16_t)(end - pos);
            break;
        }
        edit(k, t, c);
        switch (k->d) {
        case 0: n->vel = (uint8_t)(v < 1 ? 1 : v > 127 ? 127 : v), cl->t[n->step].gvel = 0; break;       /* (the note has its own now: the step's ghost of it is gone) */
        case 1: n->len = (uint16_t)(v < 1 ? 1 : v > FD_NS * FD_SUB ? FD_NS * FD_SUB : v), cl->t[n->step].glen = 0; break;
        case 2: n->pitch = (uint8_t)(v < 0 ? 0 : v > 127 ? 127 : v); break;
        default: n->micro = (int8_t)(v < -23 ? -23 : v > 23 ? 23 : v), cl->t[n->step].gmicro = 0; break;
        }
        break;
    }
    case FC_NOTE_MOVE: {                                /* (docs/M0-AUDIT.md 56) */
        fd_clip *cl = &P.t[t].clip[c];
        const int pos = k->d < 0 ? 0 : k->d, ns = (pos + 6) / FD_SUB, np = (int)(k->v + 0.5f);
        fd_note *n = 0;
        if (!(k->v == k->v))
            return refuse(r, "That is not a number");
        for (i = 0; i < cl->nn && !n; i++)
            if (cl->n[i].step == k->a && cl->n[i].pitch == k->b)
                n = &cl->n[i];
        if (!n)
            return refuse(r, "No such note");
        if (ns >= FD_NS || np < 0 || np > 127)
            return refuse(r, "No such step or pitch");
        if (ns != n->step || np != n->pitch) {
            for (i = 0; i < cl->nn; i++)
                if (&cl->n[i] != n && cl->n[i].step == ns && cl->n[i].pitch == np)
                    return refuse(r, "A note of that pitch is on that step already");
            if (ns != n->step && m_step_notes(cl, ns, 0) >= FD_CHORD)
                return refuse(r, "That step holds all the notes it can");
        }
        edit(k, t, c);
        if (ns != n->step && !m_step_notes(cl, ns, 0) && !m_step_locks(cl, ns))
            cl->t[ns] = cl->t[n->step];                 /* the step's own values go with a note to a step that had nothing */
        n->step = (uint8_t)ns, n->micro = (int8_t)(pos - ns * FD_SUB), n->pitch = (uint8_t)np;
        break;
    }
    case FC_NOTE_GROUP:
        return note_group(k, blob, nblob, r);
    case FC_NOTE_SHAPE: case FC_SHAPE_DEF:
        return shape_cmd(k, r);
    case FC_STEP_CLEAR:
        if (k->a < 0 || k->a >= FD_NS)
            return refuse(r, "No such step");
        edit(k, t, c);
        m_step_clear(SXCL(t, c), k->a);
        break;
    case FC_STEP_UNSET: {                               /* one value of a step, back to the track's own (docs/M0-AUDIT.md 164) */
        fd_clip *cl = SXCL(t, c);                       /* (a strip's too: its defaults a plain synth's, 266) */
        const fd_track *tk = SXTR(t);
        const fd_trig *def = &tk->deftrig;
        fd_trig *g;
        if (k->a < 0 || k->a >= FD_NS || k->b < 0 || k->b > 9)
            return refuse(r, "No such step, or no such value of a step");
        edit(k, t, c);
        g = &cl->t[k->a];
        if (k->b <= 2 && m_lanes_own(tk)) {             /* a kit under LANES: the chosen pad's own, back to the track's */
            for (i = 0; i < cl->nn; i++) {
                fd_note *n = &cl->n[i];
                if (n->step != k->a || n->pitch != 36 + tk->pad_sel)
                    continue;
                if (k->b == 0) n->nch = (uint8_t)(100 - def->chance);
                else if (k->b == 1) n->cond = def->cond;
                else n->nrt = (uint8_t)(def->ratch - 1);
            }
            break;
        }
        switch (k->b) {
        case 0: g->chance = def->chance; break;
        case 1: g->cond = def->cond; break;
        case 2: g->ratch = def->ratch; break;
        case 3: g->func = def->func, g->amt = def->amt; break;
        case 4: g->amt = def->amt; break;
        case 5: g->flags = (uint8_t)((g->flags & ~TF_SLIDE) | (def->flags & TF_SLIDE)); break;
        case 6: g->flags = (uint8_t)(g->flags & ~TF_MUTE); break;
        default:
            if (k->b == 7) g->gvel = 0;
            else if (k->b == 8) g->glen = 0;
            else g->gmicro = 0;
            for (i = 0; i < cl->nn; i++) {
                fd_note *n = &cl->n[i];
                if (n->step != k->a || (k->d >= 0 && n->pitch != k->d))
                    continue;
                if (k->b == 7) n->vel = 100;
                else if (k->b == 8) n->len = tk->deflen;
                else n->micro = 0;
            }
            break;
        }
        break;
    }
    case FC_CLIP_SPAN: {
        fd_clip *cl = SXCL(t, c);                       /* (a strip's too, 255) */
        edit(k, t, c);
        span_do(cl, k);
        break;
    }
    case FC_BAKE: {                                     /* (docs/M0-AUDIT.md 52) */
        static fd_bk ev[2048];
        fd_clip *cl = &P.t[t].clip[c];
        const int bars = k->a, steps = bars * 16, was = P.t[t].seq;
        int n, wrote = 0;
        if (P.t[t].type == TY_AUDIO)
            return refuse(r, "An audio track's clips are sound: there are no notes to bake");
        if (bars < 1 || bars > FD_NS / 16)
            return refuse(r, "A clip is baked to 1 to 16 bars");
        if (k->b == 1 && !z_active(t))
            return refuse(r, "No MIDI effect is switched on: there is nothing after to bake");
        rec_end_on(k);                                  /* before the run, the refusals that need none before it: nothing of a recording on its track is left for the run to change
                                                           (383, D 392); "nothing to bake" is known only after the run, when it has ended (398) */
        n = k->b == 1 ? q_bake_fx(t, c, bars, ev, (int)(sizeof ev / sizeof ev[0])) : q_bake(t, c, bars, ev, (int)(sizeof ev / sizeof ev[0]));
        for (i = 0; i < n; i++)
            wrote += ev[i].tick < (int64_t)bars * FD_BAR;
        if (!wrote)
            return refuse(r, "Its sequencer plays nothing of this clip: nothing to bake");
        if (!g_name)
            g_name = "BAKE";
        if (k->b == 1) {                                /* after the MIDI effects: they are switched off, kept, so the notes are not played through them twice; one step of undo with the notes (docs/mockups/midifx/NOTES.md 1, answer 1) */
            int s2;
            u_push_chain_clip(g_name, t, c);
            q_hush(t);
            for (s2 = 0; s2 < FD_NMFX; s2++)
                if (P.t[t].mfx[s2] != MZ_NONE)
                    P.t[t].moff |= (uint8_t)(1u << s2);
            if (was == SQ_TUMBLE)
                P.t[t].seq = SQ_STEP, P.t[t].id_seq = 0;
            touch_track(t), touch_clip(t, c);
        } else if (was == SQ_TUMBLE) {                  /* the steps are what plays from now on (as FC_SEQ_TYPE) */
            u_push_chain("BAKE", t);
            q_hush(t);
            P.t[t].seq = SQ_STEP, P.t[t].id_seq = 0;
            touch_track(t);
        }
        if (k->b == 1)
            touch_clip(t, c);
        else
            edit(k, t, c);
        cl->nn = 0, cl->nf = 0, cl->speed = 5, cl->feel = 0, cl->dir = DIR_FWD, cl->la = 0, cl->lo = 0, cl->len = (uint16_t)steps, cl->used = 1;
        for (i = 0; i < FD_NS; i++)
            m_trig_default(&cl->t[i]);
        memset(cl->lane, 0, sizeof cl->lane);
        for (i = 0, wrote = 0; i < n; i++) {
            const int64_t tk = ev[i].tick;              /* (an early first note comes before 0: step 0, nudged) */
            int s = tk < 0 ? 0 : (int)((tk + FD_STEP / 2) / FD_STEP), micro, len = ev[i].len / (FD_STEP / FD_SUB);
            if (tk >= (int64_t)bars * FD_BAR)
                continue;
            if (s >= steps)                             /* just before the end: the last step, late, not the first of a bar that is not there */
                s = steps - 1;
            micro = (int)((tk - (int64_t)s * FD_STEP) / FD_MICRO);
            micro = micro < -23 ? -23 : micro > 23 ? 23 : micro;
            wrote += m_note_add(cl, s, ev[i].pitch, ev[i].vel, len < 1 ? 1 : len > 65535 ? 65535 : len, micro) >= 0;
        }
        m_clip_fit(cl);
        if (k->b == 1)
            g_markh[t][c] = clip_hash(cl);              /* (kept for undo with the chain, above) */
        if (Q.tr[t].clip == c || was == SQ_TUMBLE)
            q_restart(t);                               /* what plays it takes it up from its start */
        r->result = cl->nn;                             /* (two that fell on one step at one pitch are one note) */
        break;
    }
    case FC_CLIP_LEN: {
        fd_clip *cl = SXCL(t, c);                       /* (a strip's too, 274) */
        edit(k, t, c);
        len_do(cl, k);
        break;
    }
    case FC_CLIP_LOOP: {                                /* the loop by the step (531): a strip's too, as CLIP_SPAN */
        fd_clip *cl = SXCL(t, c);
        edit(k, t, c);
        if (!SXT(t) && P.t[t].type == TY_AUDIO) {      /* (an audio clip's loop stays on pages: 531) */
            fd_cmd k2 = *k;
            k2.a = k->a < 0 ? 0 : (k->a >= FD_NS ? FD_NS - 1 : k->a) / 16 * 16;      /* (from step 255 at the latest, as any clip's; then its page: 641) */
            loop_do(cl, &k2);
        } else
            loop_do(cl, k);
        break;
    }
    case FC_AUDIO_CLIP: {
        fd_clip *cl = &P.t[t].clip[c];
        if (P.t[t].type != TY_AUDIO)
            return refuse(r, "Only an audio track's clips hold sound");
        if (k->a < 0 || k->a > 3)
            return refuse(r, "No such part of an audio clip");
        if (k->a == 3)
            return audio_trim(k, r);
        if (k->a == 0 && k->b >= 16)
            return refuse(r, "An audio track holds sixteen sounds");
        {                                               /* a clip given the sound just put in its place joins that step: one undo gives both back (docs/M0-AUDIT.md 132) */
            const int ps = k->a == 0 && k->b >= 0 ? u_last_place(t) : -1;
            if (ps >= 0 && ps < NPSN && PSN[ps].used == 2 && PSN[ps].t == t && PSN[ps].pad == k->b && u_join_clip(c, g_name))
                touch_clip(t, c);
            else
                edit(k, t, c);
        }
        if (k->a == 0 && k->b >= 0)
            m_au_fresh(cl);
        if (k->a == 0)
            cl->au = (uint8_t)(k->b < 0 ? 0 : k->b + 1), cl->as = 0, cl->ae = 1, cl->used = 1;
        else if (k->a == 1)
            cl->as = k->v < 0 ? 0 : k->v > cl->ae - 0.001f ? cl->ae - 0.001f : k->v;
        else
            cl->ae = k->v > 1 ? 1 : k->v < cl->as + 0.001f ? cl->as + 0.001f : k->v;
        break;
    }
    case FC_AUDIO_REC: {
        const fd_rec *q = rc_get();
        if (k->a == 1) {                                /* begin */
            int used = 0, slot = -1;
            if (k->v == 3) {                            /* a scene for a station of a radio (808): once from its start, at once, whatever the clock was doing */
                const int bars = t >= 0 && t < FD_NT ? rx_scene_bars(t, c) : 0;
                if (t < 0 || t >= FD_NT || !RADIO(t) || k->pad < 0 || k->pad >= RX_NS)
                    return refuse(r, "A scene is kept by a station of a BAD RECEPTION");
                if (c < 0 || c >= FD_NC)
                    return refuse(r, "No such scene");
                if (!bars)
                    return refuse(r, "That scene holds no clip of another track");
                if (Q.rec || Q.arec || q_counting())
                    return refuse(r, "Record is on: switch it off first");
                if (q->state != RC_IDLE)
                    return refuse(r, q->state == RC_DONE ? "The last recording is still being put away" : "A recording is under way already: end it first");
                if (!g_prep || !g_prep->pcm || (double)bars * 240 / (double)P.bpm * FD_SR + 512 > (double)g_prep->frames)
                    return refuse(r, "There was no memory to record into");
                if (!radio_room(t, k->pad, (int)((double)bars * 240 / (double)P.bpm * FD_SR), 1, r))
                    return 0;
                if (!rc_scene(t, c, k->pad, bars * 16, g_prep->pcm, g_prep->frames))
                    return refuse(r, "There was no memory to record into");
                g_prep->pcm = 0;
                r->result = bars;
                break;
            }
            if (t < 0 || t >= FD_NT || c < -1 || c >= FD_NC)
                return refuse(r, "No such clip");
            if (c < 0 && P.t[t].type != TY_AUDIO)
                return refuse(r, "Sound is recorded onto an audio track's timeline");
            if (c < 0 && Q.arec)
                return refuse(r, "The session is being written into the arrangement: end that first");
            if (c < 0 && (m_own_slot(m_tl(&P, t), P.t[t].clip) < 0 || m_tl(&P, t)->na > FD_NARR - 2))
                return refuse(r, "No room on the timeline: a track has 64 items");
            if (k->v != 0 && (c >= 0 || k->b != RS_MIX))
                return refuse(r, "A render is of the mix, onto an audio track's timeline");
            if (k->v != 0 && !P.loop_n)
                return refuse(r, "Set the loop over the bars first");
            if (k->v != 0 && (Q.rec || Q.arec))
                return refuse(r, "Record is on: switch it off first");
            if (P.t[t].type != TY_AUDIO && P.t[t].type != TY_KIT)
                return refuse(r, "Sound is recorded into an audio track's clip or a kit's pad");
            if (k->b < 0 || k->b > RS_LAST || (k->b == RS_TRACK && P.t[t].type != TY_AUDIO) || (k->b > RS_TRACK && P.t[k->b - RS_OF(0)].type == TY_EMPTY))
                return refuse(r, "No such thing to record from");
            if (q->state != RC_IDLE)
                return refuse(r, q->state == RC_TAIL || q->state == RC_DONE ? "The last recording is still being put away" : "A recording is under way already: end it first");
            if (P.t[t].type == TY_KIT) {                /* a kit: into the pad said, which is its own place (docs/M0-AUDIT.md 98). It keeps no bars */
                if (k->pad < 0 || k->pad >= FD_NPAD)
                    return refuse(r, "No such pad");
                if (!g_prep || !g_prep->pcm || !rc_start(t, c, k->pad, k->b, k->d, g_prep->pcm, g_prep->frames))
                    return refuse(r, "There was no memory to record into");
                rc_free();
                g_prep->pcm = 0;
                r->result = k->pad;
                break;
            }
            used = (int)au_used(t);                     /* a place no clip plays, nor a copied one (390): what is played is never recorded over, so undo has something to go back to */
            for (i = 0; i < 16 && slot < 0; i++)
                if (!(used >> i & 1))
                    slot = i;
            if (slot < 0)
                return refuse(r, "Every sound of that track is played by a clip: empty one first");
            if (k->v != 0) {                            /* a render (805): the loop once from its start, at once, whatever the clock was doing */
                const int was = Q.playing, back = Q.apos;
                if (!g_prep || !g_prep->pcm)
                    return refuse(r, "There was no memory to record into");
                const int parts = ((int)P.loop_n + FD_NS - 1) / FD_NS;      /* (a clip for every sixteen bars, and one more where an item is split round it) */
                if (own_room(t) < parts + 1 || P.t[t].na + parts + 1 > FD_NARR)
                    return refuse(r, "No room on the timeline: a track has 64 items");
                if ((double)P.loop_n * 15.0 / (double)P.bpm * FD_SR + 1024 > (double)g_prep->frames)
                    return refuse(r, "The loop is longer than a render can hold");
                q_play(0);
                q_arr_seek16((int)P.loop_a);
                rc_start_tl(t, slot, RS_MIX, 0, g_prep->pcm, g_prep->frames);
                g_prep->pcm = 0;
                rc_render(k->v == 2 ? 2 : 1, (int)P.loop_n, was, back);
                q_play(1);
                rc_tl_began();
                r->result = slot;
                break;
            }
            if (!g_prep || !g_prep->pcm || !(c < 0 ? rc_start_tl(t, slot, k->b, k->d, g_prep->pcm, g_prep->frames) : rc_start(t, c, slot, k->b, k->d, g_prep->pcm, g_prep->frames)))
                return refuse(r, "There was no memory to record into");
            g_prep->pcm = 0;                            /* the recorder's now */
            if (c < 0) {
                if (!(P.afol >> t & 1))
                    q_arr_follow(t, 1), touch_project();      /* (recorded where it is heard: the track plays its timeline) */
                if (!Q.playing) {
                    q_play(1);                          /* counted in first, or at once */
                    if (Q.playing)
                        rc_tl_began();
                }
            }
            r->result = slot;
        } else if (k->a == 0) {                         /* end */
            const int rn = q->rn, sc = q->sc, how = rc_stop();
            if (!how)
                return refuse(r, "Nothing is being recorded");
            r->result = how == 2 ? rec_land() : 0;
            if (sc)
                rc_scene_over(0);
            if (rn)
                rc_render_over(0);
        } else if (k->a == 2) {                         /* drop */
            if (q->state != RC_WAIT && q->state != RC_ON && q->state != RC_END)
                return refuse(r, q->state == RC_IDLE ? "Nothing is being recorded" : "It is recorded already: undo takes it out of its clip");
            rc_drop();
            if (q->sc)                                  /* (a scene called off: what played before is there again, and it stands) */
                rc_scene_over(0);
            if (q->rn)                                  /* (a render called off: stopped, the playhead where it stood) */
                rc_render_over(0);
        } else if (k->a == 4) {                         /* the land */
            if (!rc_internal())
                return refuse(r, "Only the engine lands a recording");
            r->result = rec_land();
        } else if (k->a == 3) {                         /* the settle */
            const int rt = q->t, slot = q->slot, dead = q->dead, sc = q->sc, six = q->ln;
            float *lent;
            int how;
            if (q->state != RC_DONE)
                return refuse(r, "No recording waits to be put away");
            if (sc) {                                   /* a scene is the station's now (808), one step of undo; or is none: called off, or the radio is gone */
                d_trash(rc_take());
                r->result = 0;
                if (dead)
                    break;
                if (!RADIO(rt) || !g_prep || !g_prep->pcm || !radio_room(rt, slot, g_prep->frames, 1, r)) {       /* (why is said by who asked for it: ctl_badrec.c) */
                    if (!RADIO(rt)) rc_scene_lost("", "That track is no radio any more");
                    else if (!g_prep || !g_prep->pcm) rc_scene_lost("NO MEMORY", "There was no memory for it");
                    else rc_scene_lost("NO ROOM", r->err);
                    break;
                }
                grab_keep("SCENE KEPT", rt, slot);
                P.t[rt].sblob[RXB_KEPT + slot] = (int16_t)six;
                q_hush(rt);
                m_pad_sample(&P.t[rt].slot[slot]);
                d_sample_set2(rt, slot, g_prep->pcm, g_prep->frames, 1, FD_SR, g_prep->name);
                g_prep->pcm = 0;                        /* the sampler's now */
                if (g_prep->ref[0])
                    snprintf(P.t[rt].slot[slot].path, sizeof P.t[rt].slot[slot].path, "%s", g_prep->ref);
                m_ids_fix(&P);
                touch_track(rt);
                rc_scenes(1), r->result = 1;
                break;
            }
            lent = rc_take();
            how = d_sample_settle(rt, slot, lent, !dead && g_prep ? g_prep->pcm : 0);     /* 2: the place still plays the long memory and there is no copy: the sampler keeps it */
            if (how == 1 || (how == 2 && g_prep && g_prep->ref[0])) {
                if (how == 1)
                    g_prep->pcm = 0;                    /* the sampler's now */
                if (g_prep->ref[0])                     /* stored with the project: the project names that file */
                    snprintf(P.t[rt].slot[slot].path, sizeof P.t[rt].slot[slot].path, "%s", g_prep->ref);
                touch_track(rt);
            }
            if (how != 2)
                d_trash(lent);                          /* nothing reads it any more */
            r->result = how;
        } else
            return refuse(r, "No such thing to do with a recording");
        break;
    }
    case FC_CLIP_OP:                                    /* (cmd_clip.c, 499) */
        return clip_op(k, r);
    case FC_CLIP_NAME:
        edit(k, t, c);
        name_from(SXCL(t, c)->name, sizeof SXCL(t, c)->name, blob, nblob);     /* (a strip's too, 274) */
        SXCL(t, c)->used = 1;
        break;
    case FC_CLIP_COPY:                                  /* (cmd_clip.c, 499) */
        return clip_copy(k, r);
    case FC_CLIP_HOLD:
        return clip_hold(k, r);
    case FC_CLIP_PUT:
        return clip_put(k, r);
    case FC_CLIP_MOVE:                                  /* (cmd_clip.c, 498) */
        return clip_move(k, r);
    case FC_LANE_SET: {
        fd_track *tr = &P.t[t];
        fd_clip *cl = &tr->clip[c];
        fd_lane *q = &cl->lane[k->a & (FD_NLANE - 1)];
        fd_slot *s = &tr->slot[k->a & (FD_NLANE - 1)];
        const int v = k->d;
        if (k->a < 0 || k->a >= FD_NLANE || k->b < 0 || k->b > 4)
            return refuse(r, "No such lane or lane value");
        if (k->b == 4) {                                /* its pad's pitch: the pad's, so the track's */
            if (s->src == SRC_DRUM)
                s->d[DR_PITCH] = (float)(v < 24 ? 24 : v > 108 ? 108 : v);
            else
                s->p[SM_TUNE] = 0.5f + (float)(v < -24 ? -24 : v > 24 ? 24 : v) / 48.0f;
            touch_track(t);
            break;
        }
        edit(k, t, c);
        switch (k->b) {
        case 0: q->len = (uint8_t)(v < 0 ? 0 : v > FD_LANE_MAX ? FD_LANE_MAX : v); break;
        case 1: q->speed = (uint8_t)(v < 0 || v >= FD_NSPEED ? 0 : v + 1); break;
        case 2: q->dir = (uint8_t)(v < 0 || v >= DIR_N ? 0 : v + 1); break;
        default: m_lane_euclid(cl, k->a, v, 100, tr->deflen); break;
        }
        cl->used = 1;
        break;
    }
    case FC_TUMBLE: {
        fd_clip *cl = &P.t[t].clip[c];
        if (k->a < 0 || k->a > 3)
            return refuse(r, "No such thing to do to the polygon");
        if (k->a == 0 && cl->tn >= FD_NBALL)
            return refuse(r, "The polygon holds twelve notes, which is all it holds");
        edit(k, t, c);
        cl->used = 1;
        if (k->a == 0)
            cl->tp[cl->tn++] = (uint8_t)(k->b < 0 ? 0 : k->b > 127 ? 127 : k->b);
        else if (k->a == 1) {
            const int at = k->b < 0 ? cl->tn - 1 : k->b;
            if (at >= 0 && at < cl->tn) {
                memmove(&cl->tp[at], &cl->tp[at + 1], (size_t)(cl->tn - at - 1));
                cl->tp[--cl->tn] = 0;
            }
        } else if (k->a == 2)
            cl->tn = 0, memset(cl->tp, 0, sizeof cl->tp);
        else
            cl->tseed = (uint16_t)(k->d < 0 ? 0 : k->d > 65535 ? 65535 : k->d);
        r->result = cl->tn;
        break;
    }
    case FC_STEP_TOOL: {
        static const fd_track none;                     /* (a strip's steps are one row, of no pitch it sounds: the tools take it as a synth's, as its SEQ's do: 278) */
        fd_clip *cl = SXCL(t, c);
        const fd_track *tk = SXT(t) ? &none : &P.t[t];
        if (k->a < 0 || k->a >= TL_N)
            return refuse(r, "No such tool");
        if (k->b > 127)
            return refuse(r, "No such pitch");
        if ((k->a == TL_EUCLID || k->a == TL_INVERT || (k->a == TL_DENSITY && k->d > 100)) && k->b < 0)
            return refuse(r, "That tool works on one row of notes: say which pitch");
        {
            int a0 = -1, n0 = 0;
            if (k->v >= 1.0f) {                         /* one page alone: its sixteen steps, or as far as the clip goes on it */
                const int end = m_clip_start(cl) + cl->len, full = cl->pages * 16, reach = end > full - 16 ? end : full;
                a0 = ((int)k->v - 1) * 16;
                if (a0 >= reach || a0 >= FD_NS)
                    return refuse(r, "No such page");
                n0 = reach - a0 < 16 ? reach - a0 : 16;
            }
            edit(k, t, c);
            r->result = m_tool_span(tk, cl, k->a, k->b, k->d, 100, SXT(t) ? FD_SUB : P.t[t].deflen, a0, n0);
        }
        break;
    }
    case FC_FN: {
        fd_clip *cl = SXCL(t, c);
        const int at = k->b, v = k->d;
        if (SXT(t) && ((k->a == 0 && (v == LF_TRANS || v == LF_STRUM || v == LF_VEL)) || (k->a == 5 && (v == LF_TRANS || v == LF_STRUM || v == LF_VEL))))
            return refuse(r, "That function works on notes. A return's clip holds locks only");      /* (TRANSPOSE, STRUM, VELOCITY: none on a return, the design session's Q3) */
        if (k->a == 0 && (v <= LF_NONE || v >= LF_N))
            return refuse(r, "No such function");
        if (k->a == 0 && cl->nf >= FD_NFN)              /* (before the step of undo is kept: 813) */
            return refuse(r, "That clip has six functions, which is all it holds");
        edit(k, t, c);
        cl->used = 1;
        switch (k->a) {
        case 0: r->result = m_fn_add(cl, v); break;
        case 1: m_fn_del(cl, at); break;
        case 2: m_fn_move(cl, at, v); break;
        case 3: m_fn_set(cl, at, v); break;
        case 4: if (at >= 0 && at < cl->nf) cl->fn[at].off = (uint8_t)(v == 0); break;
        case 5: if (at >= 0 && at < cl->nf && v > LF_NONE && v < LF_N) cl->fn[at].kind = (uint8_t)v, cl->fn[at].amt = FD_LF[v].def; break;
        default: break;
        }
        break;
    }

    /* ---------------------------------------------------------------- routes between tracks */
    case FC_AUDIO_FROM: {
        fd_track *io = &P.t[t];
        if (k->a > AF_NONE || k->b > MON_AUTO)
            return refuse(r, k->b > MON_AUTO ? "No such way to hear it" : "No such thing to take sound from");
        if (io->type == TY_EMPTY)
            return refuse(r, "That track holds nothing yet");
        if (k->a >= AF_TRACK && k->a < AF_NONE && k->a != io->afrom) {
            if (k->a - AF_TRACK == t)
                return refuse(r, "A track cannot take its own sound as its input");
            if (io_reaches(t, k->a - AF_TRACK))
                return refuse(r, "That track is fed by this one: the sound would go round");
        }
        if (k->a >= 0)
            io->afrom = (uint8_t)k->a;
        if (k->b >= 0)
            io->mon = (uint8_t)k->b;
        io->ain = (uint8_t)(io->mon == MON_IN && io->afrom <= 2 ? io->afrom + 1 : 0);
        touch_track(t);
        break;
    }
    case FC_ROUTE: {
        const char *why = m_route_why(&P, k->a, k->b);
        const int src = k->a / 4, notes = k->a % 4 == PT_EV_OUT, dst = k->b == PT_MASTER ? 0 : k->b / 4 + 1;
        const int n = (int)(k->v + 0.5f);               /* which channel, or which side */
        if (why)
            return refuse(r, why);
        if (k->a == PT_MIDI_IN) {                       /* which channel from outside a track hears: one, or (off) every one */
            P.t[k->b / 4].mi = (uint8_t)(!k->d ? 0 : n >= 1 && n <= 16 ? n : 0);
            touch_track(k->b / 4);
            break;
        }
        if (k->a == PT_AUDIO_IN) {                      /* the sound from outside into a track: both sides, the left, the right */
            fd_track *io = &P.t[k->b / 4];              /* (as Audio From and Monitor: the outside sound, heard always, or not heard) */
            io->ain = (uint8_t)(!k->d ? 0 : n >= 1 && n <= 2 ? n + 1 : 1);
            io->mon = io->ain ? MON_IN : MON_OFF;
            if (io->ain)
                io->afrom = (uint8_t)(io->ain - 1);
            touch_track(k->b / 4);
            break;
        }
        if (k->b == PT_MIDI_OUT) {                      /* a track's notes out as MIDI, on a channel */
            q_hush(src);                                /* what sounds out there ends on the channel it began on */
            P.t[src].mo = (uint8_t)(!k->d ? 0 : n >= 1 && n <= FD_MPE ? n : 1), q_mpe_new(src);
            touch_track(src);
            break;
        }
        if (notes) {
            if (k->d && k->b == PT_MASTER)
                return refuse(r, "Notes cannot go to the master: it takes sound");
            /* d 1: only there (the Move's one choice); 2: there as well; 0: not there (docs/M0-AUDIT.md 136) */
            const uint8_t bit = (uint8_t)(1u << (dst - 1)), was = P.t[src].evs,
                          now = k->d == 1 ? bit : k->d == 2 ? (uint8_t)(was | bit) : (uint8_t)(was & ~bit);
            if (now != was)
                q_hush(src);                            /* its sounding notes end where they are before they are sent somewhere else */
            P.t[src].evs = now;
        } else
        {
            fd_track *o = &P.t[src];
            if (k->d && dst && io_reaches(dst - 1, src))
                return refuse(r, "That track takes its input from this one: the sound would go round");
            if (k->d == 1)                              /* only there: the master, or that one track */
                o->outs = dst ? (uint8_t)(1u << (dst - 1)) : 0, o->nomst = dst != 0;
            else if (k->d == 2 && dst)                  /* there as well (docs/M0-AUDIT.md 136) */
                o->outs |= (uint8_t)(1u << (dst - 1));
            else if (k->d == 2)
                o->nomst = 0;
            else if (dst)                               /* not there; with nowhere else to go, to the master */
                o->outs &= (uint8_t)~(1u << (dst - 1));
            else if (!o->outs)
                return refuse(r, "Its sound goes nowhere else: send it into a track first");
            else
                o->nomst = 1;
            m_route_fix(o, src);
        }
        touch_track(src);
        break;
    }

    /* ---------------------------------------------------------------- the arrangement */
    case FC_ARR_LANE: {                                 /* (a strip's at FD_NT + s: its level, a return's pan and mute, 515; pad 0 and up: its lane by number, 516) */
        fd_tline *tr = m_tl(&P, t);
        int lane = -1, i2;
        float pv = k->v;
        if (k->a < 0 || k->a > 2 || k->pad >= tr->nal)
            return refuse(r, "No such thing to do to a lane on the timeline");
        if (k->pad >= 0)
            lane = k->pad;
        else {
            if (k->a == 2 ? k->b < -1 || k->b > MX_LMUTE : k->b < 0 || k->b > MX_LMUTE)
                return refuse(r, "The timeline has lanes for the level, the pan, the two sends and the mute");
            if (SXT(t) && k->b >= 0 && !sx_lane_ok(t - FD_NT, k->b))
                return refuse(r, t - FD_NT == 2 ? "The master's lane on the timeline is its level" : "A return's lanes on the timeline are its level, its pan and its mute");
            lane = k->b >= 0 ? m_al_find(tr, 0, k->b) : -1;
        }
        if (k->a != 2 && (k->d < 0 || k->d > 65535))
            return refuse(r, "No such place on the timeline");
        if (k->a == 0) {                                /* (every refusal before anything is kept or changed) */
            if (!isfinite(pv))
                return refuse(r, "That is not a number");
            if (lane < 0 && tr->nal >= FD_NAL)
                return refuse(r, NO_LANE_ROOM);
            for (i2 = 0; lane >= 0 && i2 < tr->napt && !(tr->apt[i2].lane == lane && tr->apt[i2].pos == k->d); i2++)
                ;
            if (tr->napt >= FD_NAPT && (lane < 0 || i2 == tr->napt))
                return refuse(r, "That track's lanes on the timeline have no room for another point");
            if (lane >= 0 && tr->al[lane].inst) {       /* a device's value: kept within what it can be, as PARAM_SET keeps it */
                const fd_param *q = lane_param(t, tr->al[lane].inst, tr->al[lane].param);
                if (q)
                    pv = q->kind == K_CONT ? (pv < 0 ? 0 : pv > 1 ? 1 : pv) : pv < q->min ? q->min : pv > q->max ? q->max : floorf(pv + 0.5f);
            }
        }
        if (!(k->flags & FD_CF_CONT))                   /* a gesture's first change: a step of undo (docs/mockups/arranger/NOTES.md 5) */
            u_push_arr(k->a == 2 ? "CLEAR LANE" : "LANE POINT", t);
        if (k->a == 0) {
            if (lane < 0) {                             /* the mixer's lane, made and shown as a point is put in it */
                lane = m_al_add(tr, 0, k->b);
                tr->al[lane].show = 1, touch_view(t);
            }
            m_apt_set(tr, k->d, lane, !tr->al[lane].inst && tr->al[lane].param == MX_LMUTE ? (pv > 0.5f ? 1.0f : 0.0f) : pv);
        } else if (k->a == 1) {
            if (lane >= 0)
                m_apt_clear(tr, lane, k->d, k->d + 1);
        } else if (lane >= 0 || (k->pad < 0 && k->b < 0))
            m_apt_clear(tr, lane, 0, 65536);
        r->result = tr->napt;
        touch_arr(t);
        break;
    }
    case FC_LANE_TOUCH: {                               /* a value held (a 1) or let go (a 0) by the hand: Touch, for knob moves into the lanes (518) */
        const int ss = DV_RET_BUS(k->dv) >= 0 ? DV_RET_BUS(k->dv) : DV_SFX_S(k->dv) >= 0 ? DV_SFX_S(k->dv) : DV_SMIX_S(k->dv);
        const int h = SXT(t) ? t : ss >= 0 ? FD_NT + ss : t;
        uint32_t li = (uint32_t)(k->d > 0 ? k->d : 0);
        int dv = k->dv, param = k->b;
        float v;
        if (k->a < 0 || k->a > 1)
            return refuse(r, "No such thing to do to a lane on the timeline");
        if (!li && h >= FD_NT)                          /* (a strip's value by its device: its mixer's by the lanes' numbers) */
            li = DV_SMIX_S(dv) >= 0 ? 0 : DV_RET_BUS(dv) >= 0 ? P.id_fx[ss] : DV_SFX_S(dv) >= 0 ? P.xid[ss][DV_SFX_I(dv)] : 0, param = DV_SMIX_S(dv) >= 0 ? sx_lane_of(ss, param) : param;
        else if (!li && h < FD_NT)
            li = dv == DV_SOUND ? m_src_inst(&P.t[h], m_cur_slot(&P.t[h])) : DV_INS_SLOT(dv) >= 0 ? P.t[h].id_ins[DV_INS_SLOT(dv)] : 0;
        if (!li && k->d <= 0 && (h < FD_NT ? dv != DV_MIX : DV_SMIX_S(dv) < 0))
            break;                                      /* (a value no lane can be of, a MIDI effect's, a modulator's, and a pad's routing where its id is not given: it was taken for the mixer's of the same number, 811) */
        li = lane_inst(h, li);
        if (!k->a) {
            q_touch(h, li, param, 0, 0);
            break;
        }
        if (mm_map_held(m_mm(&P, h), li ? li : h < FD_NT ? P.t[h].id_mix : SX_MIX_INST(h - FD_NT), li || h < FD_NT ? param : param == MX_PAN))
            break;                                      /* (the macro's to turn, as PARAM_SET says: the value has the macro in it, and the lane played it with the macro once more: 815) */
        if (li) {                                       /* the value as it is now */
            fd_inst in;
            if (!r_find(&P, h < FD_NT ? h : -1, li, &in))
                break;
            const fd_param *const q = in.ty && in.ty->dev ? dev_param(in.ty->dev, param) : 0;
            if (!q || (in.role == RL_STRIP && q->id >= in.np))
                return refuse(r, "No such value on that device");
            dv = r_dv(&in);
            v = in.role == RL_STRIP ? in.p[q->id] : dev_get(h < FD_NT ? h : 0, dv, param);      /* (a pad's routing keeps its values itself: 815) */
        } else if (param < 0 || param > MX_LMUTE)
            return refuse(r, "No such value on that device");
        else
            v = h < FD_NT ? dev_get(h, DV_MIX, param) : param == MX_LMUTE ? (float)(P.rmute >> (h - FD_NT) & 1) : dev_get(0, DV_SMIX0 + h - FD_NT, param == MX_PAN ? 1 : 0);
        r->result = lane_take(h, li, param, v, h < FD_NT ? dv : DV_SMIX_S(k->dv) >= 0 ? k->dv : dv, h < FD_NT || DV_SMIX_S(k->dv) < 0 ? param : k->b, v);
        break;
    }
    case FC_ARR_SPAN: {                                 /* a lane's points over a span taken out: from sixteenth a up to (not at) d (518). A step of undo */
        fd_tline *tr = m_tl(&P, t);
        const int n0 = tr->napt;
        if (k->pad < 0 || k->pad >= tr->nal || k->a < 0 || k->d < k->a)
            return refuse(r, "No such thing to do to a lane on the timeline");
        if (!(k->flags & FD_CF_CONT))
            u_push_arr(g_name ? g_name : "CLEAR LANE", t);
        m_apt_clear(tr, k->pad, k->a, k->d > 65536 ? 65536 : k->d);
        r->result = n0 - tr->napt;
        touch_arr(t);
        break;
    }
    case FC_ARR_RAMP: {                                 /* a ramp in a lane, as points (the arranger on the Move, decided 5: 612). A step of undo */
        fd_tline *tr = m_tl(&P, t);
        const int lane = k->pad, a = k->a, d = k->d, bend = k->b;
        const int jump = lane >= 0 && lane < tr->nal && (tr->al[lane].inst ? tr->al[lane].jump : tr->al[lane].param == MX_LMUTE);
        const float p = powf(4.0f, (float)-bend / 100.0f);     /* BEND: the share of the way gone at x of it is x to the power p (4 at -100, 1 at 0, 1/4 at +100) */
        float s, e = k->v;
        int i2, n = 0, x;
        if (lane < 0 || lane >= tr->nal)
            return refuse(r, "No such lane on the timeline");
        if (a < 0 || d <= a || d > 65535)
            return refuse(r, "A ramp goes from one place on the timeline to a later one");
        if (bend < -100 || bend > 100)
            return refuse(r, "BEND goes from -100 to 100");
        if (nblob >= 4)
            memcpy(&s, blob, 4);
        else {
            int has;
            s = m_apt_value(tr, lane, (float)a, jump, &has);
            if (!has)
                return refuse(r, "The lane has no value there: give the ramp its start");
        }
        if (!isfinite(s) || !isfinite(e))
            return refuse(r, "That is not a number");
        for (i2 = 0; i2 < tr->napt; i2++)               /* (the points it replaces, for the room) */
            n += tr->apt[i2].lane == lane && tr->apt[i2].pos >= a && tr->apt[i2].pos <= d;
        if (tr->napt - n + (bend ? d - a + 1 : 2) > FD_NAPT)
            return refuse(r, "That track's lanes on the timeline have no room for another point");
        if (!(k->flags & FD_CF_CONT))
            u_push_arr(g_name ? g_name : "RAMP", t);
        m_apt_clear(tr, lane, a, d + 1);
        for (x = a; x <= d; x += bend ? 1 : d - a) {    /* (straight: its two ends, a line between them) */
            const float f = (float)(x - a) / (float)(d - a);
            float pv = s + (e - s) * (x == d ? 1.0f : powf(f, p));
            if (tr->al[lane].inst) {                    /* a device's value: kept within what it can be, as ARR_LANE keeps it */
                const fd_param *q = lane_param(t, tr->al[lane].inst, tr->al[lane].param);
                if (q)
                    pv = q->kind == K_CONT ? (pv < 0 ? 0 : pv > 1 ? 1 : pv) : pv < q->min ? q->min : pv > q->max ? q->max : floorf(pv + 0.5f);
            } else if (tr->al[lane].param == MX_LMUTE)
                pv = pv > 0.5f ? 1.0f : 0.0f;
            m_apt_set(tr, x, lane, pv);
        }
        r->result = tr->napt;
        touch_arr(t);
        break;
    }
    case FC_ARR_ALANE: {                                /* a lane added or taken out (docs/ARRANGER-STRIPS-SPEC.md 5, audit 516) */
        fd_tline *tr = m_tl(&P, t);
        if (k->a == 0) {                                /* a lane of device d's value b (d 0, or the mixer's own id: the mixer's), shown: made if it has none, a step of undo */
            const uint32_t inst = lane_inst(t, (uint32_t)k->d);
            int lane;
            if (inst ? !lane_param(t, inst, k->b) : k->b < 0 || k->b > MX_LMUTE || (SXT(t) && !sx_lane_ok(t - FD_NT, k->b)))
                return refuse(r, "That value has no lane: it cannot be automated");
            if ((lane = m_al_find(tr, inst, k->b)) < 0) {
                if (tr->nal >= FD_NAL)
                    return refuse(r, NO_LANE_ROOM);
                u_push_arr(g_name ? g_name : "ADD LANE", t);
                lane = m_al_add(tr, inst, k->b);
                if (inst)
                    tr->al[lane].jump = (uint8_t)(lane_param(t, inst, k->b)->kind != K_CONT);
                touch_arr(t);
            }
            tr->al[lane].show = 1;
            r->result = lane;
            touch_view(t);
        } else if (k->a == 1) {                         /* lane pad taken out with every point in it: a step of undo */
            if (k->pad < 0 || k->pad >= tr->nal)
                return refuse(r, "No such thing to do to a lane on the timeline");
            u_push_arr(g_name ? g_name : "DELETE LANE", t);
            m_al_del(tr, k->pad);
            r->result = tr->nal;
            touch_arr(t), touch_view(t);
        } else
            return refuse(r, "No such thing to do to a lane on the timeline");
        break;
    }
    case FC_ARR_PUT: {                                  /* (in bars, as before the timeline went by sixteenths) */
        const int len = k->b > 999 ? 999 * 16 : k->b * 16;
        if (k->d < 0 || k->d >= FD_NCA || k->a < 0 || k->b < 1 || !m_tclips(&P, t)[k->d].used)     /* (an empty session slot too: refused, nothing changed: the design session's answer 5, 515) */
            return refuse(r, "No such clip, or no length");
        if (k->a > FD_ARR_END / 16)                     /* (as ARR_LAY: 813) */
            return refuse(r, "That does not fit on the timeline");
        if (!m_arr_fits(m_tl(&P, t), k->a * 16, len))
            return refuse(r, "No room on the timeline: a track has 64 items");
        u_push_arr("LAY ITEM", t);
        r->result = m_arr_put(m_tl(&P, t), k->a * 16, len, k->d);
        touch_arr(t);
        break;
    }
    case FC_ARR_DEL:
        if (m_arr_at(m_tl(&P, t), k->a * 16) < 0)
            break;
        u_push_arr("DELETE ITEM", t);
        m_arr_del(m_tl(&P, t), m_arr_at(m_tl(&P, t), k->a * 16));
        touch_arr(t);
        break;
    case FC_ARR_MOVE: {
        fd_tline *const tl = m_tl(&P, t);
        const int at = m_arr_at(tl, k->a * 16);
        fd_arr it;
        if (at < 0)
            break;
        if (k->b > FD_ARR_END / 16)                     /* (it is taken off before it is laid again: 813) */
            return refuse(r, "That does not fit on the timeline");
        u_push_arr("MOVE ITEM", t);
        it = tl->arr[at];
        m_arr_del(tl, at);
        m_arr_lay(tl, (k->b < 0 ? 0 : k->b) * 16, (k->d < 1 ? 1 : k->d > 999 ? 999 : k->d) * 16, it.clip, it.off);
        touch_arr(t);
        break;
    }
    case FC_ARR_LAY:                                    /* (an own clip's item pasted: a clip of its own too) */
        return arr_lay(k, r);
    case FC_ARR_NEW:
        return arr_new(k, r);
    case FC_ARR_BARS:
        return arr_bars(k, r);
    case FC_AUDIO_LAY:
        return audio_lay(k, r);
    case FC_ARR_GROUP:
        return arr_group(k, blob, nblob, r);
    case FC_ARR_EDIT:
        return arr_edit(t, k->a, k->b, k->d, k->pad, r);
    case FC_ARR_GRID:                                   /* the arrange view's GRID and zoom: kept with the project, no step of undo (the owner, audit 183) */
        if (k->a < -1 || k->a > 4 || k->b < -1 || k->b > 3)
            return refuse(r, "No such grid or zoom");
        if (k->a >= 0) P.agrid = (uint8_t)k->a;
        if (k->b >= 0) P.azoom = (uint8_t)k->b;
        touch_project();
        break;
    case FC_TRACK_ARM:                                  /* armed as well, or not: kept with the project, no step of undo (docs/mockups/arm/NOTES.md) */
        if (k->a && P.t[t].type == TY_AUDIO)
            return refuse(r, "An audio track is not armed as well yet: it records sound while it is the chosen track");
        if (k->a) P.arm |= (uint8_t)(1u << t);
        else P.arm &= (uint8_t)~(1u << t);
        r->result = P.arm;
        touch_project();
        break;
    case FC_ARR_VIEW: {                                 /* how a track's lanes show on the timeline: kept with the project, no step of undo (a strip's too: 515; its lanes by number, 516) */
        fd_tline *tr = m_tl(&P, t);
        int lane = -1;
        if (k->a == 0) {                                /* folded away, or shown: a track that shows none shows LEVEL */
            int i2, any = 0;
            for (i2 = 0; i2 < tr->nal; i2++)
                any |= tr->al[i2].show;
            if (!k->b && !any) {
                if ((lane = m_al_add(tr, 0, MX_LEVEL)) < 0)
                    return refuse(r, NO_LANE_ROOM);
                tr->al[lane].show = 1;
            }
            tr->alfold = (uint8_t)(k->b != 0);
            touch_view(t), touch_arr(t);
            break;
        }
        if (k->a == 3) {                                /* its row's own height; 0: small (550) */
            tr->ah = (uint16_t)(k->d <= 0 ? 0 : k->d < FD_ARH_MIN ? FD_ARH_MIN : k->d > FD_ALH_MAX ? FD_ALH_MAX : k->d);
            r->result = tr->ah;
            touch_view(t), touch_arr(t);
            break;
        }
        if ((k->a != 1 && k->a != 2) || k->pad >= tr->nal || (k->pad < 0 && (k->b < 0 || k->b > MX_LMUTE)))
            return refuse(r, "No such way to show a lane");
        if (k->pad < 0 && SXT(t) && !sx_lane_ok(t - FD_NT, k->b))
            return refuse(r, t - FD_NT == 2 ? "The master's lane on the timeline is its level" : "A return's lanes on the timeline are its level, its pan and its mute");
        lane = k->pad >= 0 ? k->pad : m_al_find(tr, 0, k->b);
        if (lane < 0 && k->a == 1 && !k->d)             /* (a mixer's lane it has not: hidden already) */
            break;
        if (lane < 0 && (lane = m_al_add(tr, 0, k->b)) < 0)
            return refuse(r, NO_LANE_ROOM);
        if (k->a == 1)
            tr->al[lane].show = (uint8_t)(k->d != 0);
        else
            tr->al[lane].h = (uint16_t)(k->d < FD_ALH_MIN ? FD_ALH_MIN : k->d > FD_ALH_MAX ? FD_ALH_MAX : k->d);
        touch_view(t), touch_arr(t);                    /* (a lane made: its lanes are the timeline's too) */
        break;
    }
    default:
        return refuse(r, "No such command");
    }
    return 1;
}
