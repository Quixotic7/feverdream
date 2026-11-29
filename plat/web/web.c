/* SPDX-License-Identifier: MPL-2.0 */
/* Feverdream in the browser: the core's model, sound and sequencer as one WebAssembly module, run inside an
 * AudioWorklet (web/js/worklet.js). The page has its own screen and controls, so the Move's control layer, screen and
 * lights (ctl.c, ui.c, leds.c) are left out. Everything here is called from the audio thread: the worklet takes the
 * page's commands between blocks, so no lock is needed. */
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "core.h"

#define EXPORT __attribute__((used, visibility("default")))

/* what the left-out parts of the core would have supplied */
void app_lock(void) {}
void app_unlock(void) {}
void st_mark(void) {}
void say(const char *fmt, ...) { (void)fmt; }
void say_view(void) {}

static float g_out[256];        /* left then right, a block of 128 */
#define TS 20                   /* numbers a track in w_state */
static float g_state[16 + FD_NT * TS];
static uint8_t g_steps[4 + FD_NS * 4];
static char w_txt[2048];

static void note(int t, int c, int step, int pitch, int vel, int len)
{
    m_note_add(&P.t[t].clip[c], step, pitch, vel, len * FD_SUB, 0);
}

static void demo(void)
{
    static const uint8_t KICK[4] = { 0, 4, 8, 12 }, KICK2[5] = { 0, 3, 6, 10, 12 }, BASS[6] = { 0, 3, 6, 8, 11, 14 },
                         BP[6] = { 36, 36, 39, 36, 43, 41 }, CH[3][3] = { { 60, 63, 67 }, { 56, 60, 63 }, { 58, 62, 65 } };
    int i, k, c;
    P.bpm = 120;
    m_engine_set(&P.t[2], EN_FM, 0);                    /* keys: the FM electric piano */
    m_engine_set(&P.t[5], EN_PLUCK, 0), snprintf(P.t[5].name, sizeof P.t[5].name, "STRING");
    m_engine_set(&P.t[7], EN_FM, 1), snprintf(P.t[7].name, sizeof P.t[7].name, "BELL");
    for (i = 0; i < 8; i++)                             /* the second kit: all drum synths */
        m_drum_preset(&P.t[4].slot[i], i);
    snprintf(P.t[4].name, sizeof P.t[4].name, "SYN KIT");
    P.t[2].send[1] = 0.45f, P.t[2].send[2] = 0.3f, P.t[1].send[0] = 0.0f, P.t[0].send[1] = 0.12f;
    snprintf(P.t[2].name, sizeof P.t[2].name, "KEYS");
    snprintf(P.t[3].name, sizeof P.t[3].name, "SAMPLE");
    snprintf(P.t[4].name, sizeof P.t[4].name, "PERC");
    for (c = 0; c < 3; c++) {                           /* an arrangement to start from: the three scenes in turn, the parts entering one by one */
        m_arr_put(&P.t[0], c * 4, 4, c);
        if (c)
            m_arr_put(&P.t[1], c * 4, 4, c);
        m_arr_put(&P.t[2], c * 4 + (c ? 0 : 2), c ? 4 : 2, c);
    }
    m_arr_put(&P.t[1], 2, 2, 0);
    P.loop_a = 4, P.loop_n = 4;
    {                                                   /* names, so the first thing seen reads as a song */
        static const char *const CN[3][3] = { { "BEAT A", "BEAT B", "BEAT FILL" }, { "SUB 1", "SUB 2", "SUB 3" }, { "CHORDS", "CHORDS 2", "STABS" } };
        static const char *const SN[3] = { "INTRO", "VERSE", "CHORUS" };
        for (c = 0; c < 3; c++) {
            snprintf(P.scene[c], sizeof P.scene[c], "%s", SN[c]);
            for (i = 0; i < 3; i++)
                snprintf(P.t[i].clip[c].name, sizeof P.t[i].clip[c].name, "%s", CN[i][c]);
        }
    }
    for (c = 0; c < 3; c++) {                           /* three scenes */
        fd_clip *kit = &P.t[0].clip[c], *bass = &P.t[1].clip[c], *keys = &P.t[2].clip[c];
        kit->used = bass->used = keys->used = 1;
        for (i = 0; i < (c ? 5 : 4); i++)
            note(0, c, c ? KICK2[i] : KICK[i], 36, 110, 1);
        for (i = 4; i < 16; i += 8)
            note(0, c, i, 37, 100, 1);                  /* snare */
        for (i = c == 2 ? 0 : 2; i < 16; i += c == 2 ? 1 : 4)
            note(0, c, i, 38, i % 4 == 2 ? 96 : 60, 1); /* hat */
        for (i = 0; i < 6; i++)
            note(1, c, BASS[i], BP[(i + c) % 6], 100, 2);
        for (k = 0; k < 3; k++) {
            note(2, c, 0, CH[c][k], 90, 5);
            note(2, c, 10, CH[(c + 1) % 3][k], 80, 4);
        }
    }
}

/* every pad's sound, from what the project says it holds: one of the built-in samples, or a drum synth. A sample that
 * came from a file is not in the project, so its pad falls back to the built-in one */
static void sounds(void)
{
    int t, s;
    for (t = 0; t < FD_NT; t++) {
        for (s = 0; s < 16; s++) {
            char keep[160];
            int which = P.t[t].type == TY_KIT ? s : 16;
            memcpy(keep, P.t[t].slot[s].path, sizeof keep);
            if (!strncmp(keep, "builtin:", 8))
                which = atoi(keep + 8);
            d_sample_builtin(t, s, which);
            if (P.t[t].slot[s].src == SRC_DRUM)         /* a drum synth pad keeps its preset's name */
                memcpy(P.t[t].slot[s].path, keep, sizeof keep);
        }
        Q.tr[t].clip = -1, Q.tr[t].queued = -1;
    }
}
EXPORT void w_init(void)
{
    m_project_init(&P);
    demo();
    d_init();
    q_init();
    sounds();
}

EXPORT float *w_render(int frames)
{
    if (frames > 128)
        frames = 128;
    q_process(g_out, g_out + 128, frames);
    return g_out;
}

EXPORT void w_play(int on)
{
    int t;
    if (on && !Q.playing && !Q.arr)
        for (t = 0; t < FD_NT; t++)                     /* a first Play starts what is chosen on each track */
            if (Q.tr[t].clip < 0 && Q.tr[t].queued < 0 && P.t[t].clip[P.t[t].clip_sel].used && !m_clip_empty(&P.t[t].clip[P.t[t].clip_sel]))
                Q.tr[t].clip = (int8_t)P.t[t].clip_sel;
    q_play(on);
}

EXPORT void w_launch(int t, int c)
{
    if (t < 0 || t >= FD_NT || c >= FD_NC)
        return;
    if (c >= 0) {
        P.t[t].clip_sel = (uint8_t)c;
        P.t[t].clip[c].used = 1;
    }
    q_launch(t, c, !Q.playing);
    if (c >= 0 && !Q.playing)
        q_play(1);
}

EXPORT void w_scene(int c)
{
    int t;
    for (t = 0; t < FD_NT; t++)
        w_launch(t, P.t[t].clip[c].used && !m_clip_empty(&P.t[t].clip[c]) ? c : -1);
}

EXPORT void w_master(float v) { P.master = v < 0 ? 0 : v > 1 ? 1 : v; }
EXPORT void w_bpm(float bpm) { P.bpm = bpm < 20 ? 20 : bpm > 300 ? 300 : bpm; }
EXPORT void w_pad(int t, int pitch, int vel) { q_pad(t, pitch, vel); }
EXPORT void w_padsel(int t, int pad) { P.t[t].pad_sel = (uint8_t)(pad & 15); }
EXPORT void w_stopall(void)
{
    int t;
    for (t = 0; t < FD_NT; t++)
        q_launch(t, -1, 0);
}
EXPORT void w_mute(int t, int on) { P.t[t].mute = (uint8_t)on; }
/* The step chosen for locking, or -1. While one is chosen, setting a sound parameter that can be locked writes a lock
 * on that step of that clip instead of moving the track's own value, and w_params shows the step's values. */
static int g_lclip, g_lstep = -1;
EXPORT void w_lockstep(int c, int step) { g_lclip = c & (FD_NC - 1), g_lstep = step; }

static int lockable(int t, int dv, int id)
{
    const fd_dev *d = dev_of(t, dv);
    const fd_param *p = d ? dev_param(d, id) : 0;
    return dv == DV_SOUND && g_lstep >= 0 && p && (p->flags & PF_LOCK);
}

EXPORT void w_set(int t, int dv, int id, float v)
{
    if (lockable(t, dv, id)) {
        P.t[t].clip[g_lclip].used = 1;
        m_lock_set(&P.t[t].clip[g_lclip], g_lstep, id, v);
    } else
        dev_set(t, dv, id, v);
}
EXPORT void w_unlock(int t, int id)                    /* take one lock off the chosen step; id -1: all of them */
{
    fd_clip *c = &P.t[t].clip[g_lclip];
    int i;
    if (g_lstep < 0)
        return;
    if (id >= 0)
        m_lock_del(c, g_lstep, id);
    else
        for (i = c->nl - 1; i >= 0; i--)
            if (c->l[i].step == g_lstep)
                m_lock_del(c, g_lstep, c->l[i].param);
}
EXPORT float w_get(int t, int dv, int id) { return dev_get(t, dv, id); }

/* a step of a clip, on or off for one pitch */
EXPORT void w_toggle(int t, int c, int step, int pitch)
{
    fd_clip *cl = &P.t[t].clip[c];
    int idx[FD_CHORD], n = m_step_notes(cl, step, idx), i;
    for (i = 0; i < n; i++)
        if (cl->n[idx[i]].pitch == pitch) {
            m_note_del(cl, idx[i]);
            return;
        }
    cl->used = 1;
    m_note_add(cl, step, pitch, 100, P.t[t].deflen, 0);
    if (!Q.playing)
        q_audition(t, cl, step);
}

/* the transport and every track, as numbers the page reads back */
EXPORT float *w_state(void)
{
    float *s = g_state;
    const int64_t tk = Q.tick < 0 ? 0 : Q.tick;        /* before the first step the clock is a tick short of zero */
    int t, c;
    s[0] = (float)Q.playing, s[1] = P.bpm, s[2] = (float)(tk / FD_BAR), s[3] = (float)(tk % FD_BAR / (4 * FD_STEP)),
    s[4] = (float)(tk % (4 * FD_STEP) / FD_STEP), s[5] = d_meter(FD_NT), s[6] = (float)d_voices(), s[7] = P.master;
    s[13] = P.root, s[14] = P.scale, s[15] = 0;
    for (c = 0; c < 12; c++)                            /* which of the twelve notes the key holds */
        s[15] += (float)(m_in_scale(60 + c) ? 1 << c : 0);
    s[8] = (float)(Q.arr + 2 * Q.rec + 4 * (P.metro ? 1 : 0) + 8 * Q.arec), s[9] = (float)Q.abar, s[10] = P.loop_a, s[11] = P.loop_n, s[12] = q_arr_frac();
    for (t = 0; t < FD_NT; t++) {
        float *o = s + 16 + t * TS;
        int used = 0;
        for (c = 0; c < FD_NC; c++)
            used |= (P.t[t].clip[c].used && !m_clip_empty(&P.t[t].clip[c])) << c;
        o[0] = P.t[t].type, o[1] = Q.tr[t].clip, o[2] = Q.tr[t].queued, o[3] = (float)q_step(t), o[4] = d_meter(t),
        o[5] = (float)used, o[6] = P.t[t].mute, o[7] = P.t[t].level, o[8] = P.t[t].engine, o[9] = P.t[t].preset,
        o[10] = P.t[t].ins[0], o[11] = P.t[t].ins[1], o[12] = P.t[t].ins[2], o[13] = P.t[t].ins[3], o[14] = P.t[t].off, o[15] = P.t[t].solo,
        o[16] = P.t[t].pan, o[17] = P.t[t].send[0], o[18] = P.t[t].send[1], o[19] = P.t[t].send[2];
    }
    return g_state;
}

/* a clip's steps: its length, then for each step how many notes, the first one's pitch and velocity, how many locks */
EXPORT uint8_t *w_steps(int t, int c)
{
    const fd_clip *cl = &P.t[t].clip[c];
    int i, idx[FD_CHORD];
    g_steps[0] = (uint8_t)(cl->len & 255), g_steps[1] = (uint8_t)(cl->len >> 8), g_steps[2] = cl->speed, g_steps[3] = 0;
    for (i = 0; i < cl->len && i < FD_NS; i++) {
        const int n = m_step_notes(cl, i, idx);
        uint8_t *o = g_steps + 4 + i * 4;
        o[0] = (uint8_t)n, o[1] = n ? cl->n[idx[0]].pitch : 0, o[2] = n ? cl->n[idx[0]].vel : 0, o[3] = (uint8_t)m_step_locks(cl, i);
    }
    return g_steps;
}

/* does this step of a clip hold this pitch? a row of the lane view */
EXPORT int w_has(int t, int c, int step, int pitch)
{
    const fd_clip *cl = &P.t[t].clip[c];
    int idx[FD_CHORD], n = m_step_notes(cl, step, idx), i;
    for (i = 0; i < n; i++)
        if (cl->n[idx[i]].pitch == pitch)
            return cl->n[idx[i]].vel;
    return 0;
}

/* a device's parameters as lines of "id|label|0..1|value unit|kind|min|max|lock" (lock: 0 cannot be locked, 1 can, 2 is locked on the chosen step): the page draws from these */
EXPORT const char *w_params(int t, int dv)
{
    const fd_dev *d = dev_of(t, dv);
    int i, at = 0;
    w_txt[0] = 0;
    for (i = 0; d && i < d->npar && at < (int)sizeof w_txt - 80; i++) {
        char num[24], unit[12], spoken[64];
        const fd_lock *lk = lockable(t, dv, d->par[i].id) ? m_lock_get(&P.t[t].clip[g_lclip], g_lstep, d->par[i].id) : 0;
        const float v = lk ? lk->v : dev_get(t, dv, d->par[i].id);
        par_text(&d->par[i], v, num, unit, spoken);
        at += snprintf(w_txt + at, sizeof w_txt - (size_t)at, "%d|%s|%.4f|%s %s|%d|%g|%g|%d\n", d->par[i].id, d->par[i].label,
                       (double)par_norm(&d->par[i], v), num, unit, d->par[i].kind, (double)d->par[i].min, (double)d->par[i].max,
                       lk ? 2 : (d->par[i].flags & PF_LOCK) ? 1 : 0);
    }
    return w_txt;
}

/* the starter suite: a synth track's engine and preset, a track's inserts, a kit pad's source */
EXPORT void w_engine(int t, int engine, int preset)
{
    if (P.t[t].type != TY_SYNTH)
        return;
    d_all_off(t);
    m_engine_set(&P.t[t], engine, preset);
}
/* a track's chain of effects: swap the one at a place for another kind (0 takes it out), add one at a place, move one */
EXPORT void w_insert(int t, int slot, int kind)
{
    if (kind <= IN_NONE)
        m_insert_del(&P.t[t], slot);
    else if (slot >= m_insert_n(&P.t[t]))
        m_insert_add(&P.t[t], -1, kind);
    else
        m_insert_set(&P.t[t], slot, kind);
    x_insert_reset(t);
}
EXPORT int w_insadd(int t, int at, int kind) { const int r = m_insert_add(&P.t[t], at, kind); x_insert_reset(t); return r; }
EXPORT void w_insmove(int t, int from, int to) { m_insert_move(&P.t[t], from, to); x_insert_reset(t); }
/* a device's power: which 0 the sequencer, 1 the sound, 2 and up the effects in order */
EXPORT void w_power(int t, int which, int on)
{
    const int bit = which == 0 ? OFF_SEQ : which == 1 ? OFF_SOUND : OFF_INS << (which - 2);
    if (which < 0 || which >= 2 + FD_NINS)
        return;
    P.t[t].off = (uint8_t)(on ? P.t[t].off & ~bit : P.t[t].off | bit);
    if (!on && which < 2)
        d_all_off(t);
}
EXPORT void w_solo(int t, int on) { P.t[t].solo = (uint8_t)(on != 0); }
/* every step's trig of a clip, six bytes a step: chance, condition, ratchet, function, amount + 128, flags */
static uint8_t g_trigs[FD_NS * 6];
EXPORT uint8_t *w_trigs(int t, int c)
{
    const fd_clip *cl = &P.t[t & (FD_NT - 1)].clip[c & (FD_NC - 1)];
    int i;
    for (i = 0; i < FD_NS; i++) {
        uint8_t *o = g_trigs + i * 6;
        o[0] = cl->t[i].chance, o[1] = cl->t[i].cond, o[2] = cl->t[i].ratch, o[3] = cl->t[i].func, o[4] = (uint8_t)(cl->t[i].amt + 128), o[5] = cl->t[i].flags;
    }
    return g_trigs;
}
/* one field of one step's trig: 0 chance (1..100), 1 condition, 2 ratchet (1..8), 3 function, 4 amount (-32..32) */
EXPORT void w_trig(int t, int c, int step, int field, int v)
{
    fd_clip *cl = &P.t[t & (FD_NT - 1)].clip[c & (FD_NC - 1)];
    fd_trig *g = &cl->t[step & (FD_NS - 1)];
    switch (field) {
    case 0: g->chance = (uint8_t)(v < 1 ? 1 : v > 100 ? 100 : v); break;
    case 1: g->cond = (uint8_t)(v < 0 ? 0 : v >= FD_NCOND ? FD_NCOND - 1 : v); break;
    case 2: g->ratch = (uint8_t)(v < 1 ? 1 : v > 8 ? 8 : v); break;
    case 3: g->func = (uint8_t)(v < 0 ? 0 : v >= FN_N ? FN_N - 1 : v); break;
    case 4: g->amt = (int8_t)(v < -32 ? -32 : v > 32 ? 32 : v); break;
    default: return;
    }
    cl->used = 1;
}
/* what the functions and the conditions are called: a line of each, the names parted by "|" */
EXPORT const char *w_trignames(void)
{
    const fd_dev *d = dev_of(0, DV_SEQ);
    const fd_param *p = d ? dev_param(d, TG_COND) : 0;
    int i, at = 0;
    for (i = 0; i < FN_N; i++)
        at += snprintf(w_txt + at, sizeof w_txt - (size_t)at, "%s%s", i ? "|" : "", FD_FUNC_NAME[i]);
    at += snprintf(w_txt + at, sizeof w_txt - (size_t)at, "\n");
    for (i = 0; i < FD_NCOND && p; i++) {
        char num[24], unit[12], spoken[64];
        par_text(p, (float)i, num, unit, spoken);
        at += snprintf(w_txt + at, sizeof w_txt - (size_t)at, "%s%s", i ? "|" : "", num);
    }
    return w_txt;
}
EXPORT void w_padsrc(int t, int pad, int src, int preset)
{
    fd_slot *s = &P.t[t].slot[pad & 15];
    if (src == SRC_DRUM)
        m_drum_preset(s, preset);
    else {
        s->src = SRC_SAMPLE;
        d_sample_builtin(t, pad & 15, pad & 15);
    }
}
/* a sample from the page: w_alloc a buffer, fill it, write the name at w_namebuf, then w_sample */
static char g_name[24];
EXPORT float *w_alloc(int frames) { return frames > 0 && frames <= FD_SR * 60 ? malloc(sizeof(float) * (size_t)(frames + 4)) : 0; }
EXPORT char *w_namebuf(void) { return g_name; }
EXPORT void w_sample(int t, int slot, float *d, int frames)
{
    g_name[sizeof g_name - 1] = 0;
    if (d && frames >= 2 && P.t[t].type != TY_SYNTH)
        d_sample_set(t, slot & 15, d, frames, FD_SR, g_name);
    else
        free(d);
}
/* what a track's sound is called, and for a kit each pad: "ENGINE|PRESET" then sixteen lines of "src|name" */
EXPORT const char *w_sound(int t)
{
    const fd_track *k = &P.t[t];
    int i, at;
    if (k->type == TY_SYNTH)
        at = snprintf(w_txt, sizeof w_txt, "%s|%s\n", FD_ENGINE_NAME[k->engine % EN_N], m_preset_name(k->engine, k->preset));
    else
        at = snprintf(w_txt, sizeof w_txt, "%s|%s\n", k->type == TY_KIT ? "KIT" : "SAMPLER", d_sample_name(t, 0));
    for (i = 0; i < 16 && k->type == TY_KIT; i++) {
        const int pre = !strncmp(k->slot[i].path, "drum:", 5) ? atoi(k->slot[i].path + 5) : 0;
        at += snprintf(w_txt + at, sizeof w_txt - (size_t)at, "%d|%s\n", k->slot[i].src,
                       k->slot[i].src == SRC_DRUM ? m_drum_preset_name(pre) : d_sample_name(t, i));
    }
    return w_txt;
}

/* for the pictures: a track's scope (FD_NT: the master's), the sub synth's newest voice, a sample's outline */
static float g_scopebuf[FD_SCOPE], g_live[6];
static uint8_t g_wave[4 + 128];
EXPORT float *w_scope(int t) { d_scope(t < 0 || t > FD_NT ? FD_NT : t, g_scopebuf); return g_scopebuf; }
EXPORT float *w_live(int t)
{
    float fl = 0, al = 0;
    const int fs = d_env(t, 0, &fl), as = d_env(t, 1, &al);
    g_live[0] = fs >= 0 ? d_live(t, SY_CUT) : 0, g_live[1] = (float)fs, g_live[2] = fl, g_live[3] = (float)as, g_live[4] = al, g_live[5] = x_gain();
    return g_live;
}
EXPORT uint8_t *w_wave(int t)
{
    const int slot = P.t[t].type == TY_KIT ? P.t[t].pad_sel & 15 : 0, n = d_sample_frames(t, slot);
    int i;
    g_wave[0] = (uint8_t)n, g_wave[1] = (uint8_t)(n >> 8), g_wave[2] = (uint8_t)(n >> 16), g_wave[3] = (uint8_t)(n >> 24);
    for (i = 0; i < 128; i++) {
        const float pk = d_sample_peak(t, slot, i, 128);
        g_wave[4 + i] = (uint8_t)(pk >= 1 ? 255 : pk * 255.0f);
    }
    return g_wave;
}

EXPORT const char *w_names(void)
{
    int t, at = 0;
    for (t = 0; t < FD_NT; t++)
        at += snprintf(w_txt + at, sizeof w_txt - (size_t)at, "%s\n", P.t[t].name);
    return w_txt;
}

/* ------------------------------------------------------------------ for the page's clip editor, browser and names */
/* a track's name, from w_namebuf: at most eleven characters */
EXPORT void w_rename(int t)
{
    if (t < 0 || t >= FD_NT)
        return;
    g_name[sizeof P.t[t].name - 1] = 0;
    snprintf(P.t[t].name, sizeof P.t[t].name, "%s", g_name);
}

/* every note of a clip: its length and speed, how many notes, then four bytes a note: step, pitch, velocity and its
 * length in steps */
static uint8_t g_roll[4 + FD_NN * 4 + 4];
EXPORT uint8_t *w_roll(int t, int c)
{
    const fd_clip *cl = &P.t[t & (FD_NT - 1)].clip[c & (FD_NC - 1)];
    int i;
    g_roll[0] = (uint8_t)(cl->len & 255), g_roll[1] = (uint8_t)(cl->len >> 8), g_roll[2] = (uint8_t)(cl->nn & 255), g_roll[3] = (uint8_t)(cl->nn >> 8);
    for (i = 0; i < cl->nn && i < FD_NN; i++) {
        const int len = (cl->n[i].len + FD_SUB - 1) / FD_SUB;
        uint8_t *o = g_roll + 4 + i * 4;
        o[0] = cl->n[i].step, o[1] = cl->n[i].pitch, o[2] = cl->n[i].vel, o[3] = (uint8_t)(len < 1 ? 1 : len > 255 ? 255 : len);
    }
    return g_roll;
}

/* a note of a clip, found by its step and pitch: a new velocity, a new length in steps, or both; under 0 leaves one
 * as it is. pitch under 0: every note on the step, which is how a velocity lane sets a step */
EXPORT void w_note(int t, int c, int step, int pitch, int vel, int len)
{
    fd_clip *cl = &P.t[t & (FD_NT - 1)].clip[c & (FD_NC - 1)];
    int idx[FD_CHORD], n = m_step_notes(cl, step, idx), i;
    for (i = 0; i < n; i++)
        if (pitch < 0 || cl->n[idx[i]].pitch == pitch) {
            if (vel >= 0)
                cl->n[idx[i]].vel = (uint8_t)(vel < 1 ? 1 : vel > 127 ? 127 : vel);
            if (len >= 0)
                cl->n[idx[i]].len = (uint16_t)((len < 1 ? 1 : len > FD_NS ? FD_NS : len) * FD_SUB);
        }
}

/* a clip's length in steps: its pages grow to hold it, and notes past the end stay where they are, unheard */
EXPORT void w_cliplen(int t, int c, int len)
{
    fd_clip *cl = &P.t[t & (FD_NT - 1)].clip[c & (FD_NC - 1)];
    cl->len = (uint16_t)(len < 1 ? 1 : len > FD_NS ? FD_NS : len);
    cl->used = 1;
    m_clip_fit(cl);
}

/* one of the built-in samples into a sampler or a kit's pad: 0 to 15 the kit's sounds, 16 the sampler's own */
EXPORT void w_builtin(int t, int slot, int which)
{
    if (t < 0 || t >= FD_NT || P.t[t].type == TY_SYNTH)
        return;
    P.t[t].slot[slot & 15].src = SRC_SAMPLE;
    d_sample_builtin(t, slot & 15, which < 0 ? 0 : which > 16 ? 16 : which);
}

/* ------------------------------------------------------------------ the arrangement, for the page's arrange view */
/* every track's items: for each track how many, then five bytes an item: its bar (two), its bars (two), its clip */
static uint8_t g_arr[FD_NT * (1 + FD_NARR * 5)];
EXPORT uint8_t *w_arr(void)
{
    int t, i, at = 0;
    for (t = 0; t < FD_NT; t++) {
        g_arr[at++] = P.t[t].na;
        for (i = 0; i < P.t[t].na; i++) {
            const fd_arr *a = &P.t[t].arr[i];
            g_arr[at++] = (uint8_t)(a->bar & 255), g_arr[at++] = (uint8_t)(a->bar >> 8), g_arr[at++] = (uint8_t)(a->len & 255),
            g_arr[at++] = (uint8_t)(a->len >> 8), g_arr[at++] = a->clip;
        }
    }
    return g_arr;
}
EXPORT int w_arrlen(void)
{
    int t, n = FD_NT;
    for (t = 0; t < FD_NT; t++)
        n += P.t[t].na * 5;
    return n;
}
EXPORT int w_arrput(int t, int bar, int len, int clip) { return t < 0 || t >= FD_NT ? -1 : m_arr_put(&P.t[t], bar, len, clip); }
EXPORT void w_arrdel(int t, int bar) { if (t >= 0 && t < FD_NT) m_arr_del(&P.t[t], m_arr_at(&P.t[t], bar)); }
/* move or resize the item that covers a bar: taken out, then laid down again at its new place */
EXPORT void w_arrset(int t, int at, int bar, int len)
{
    int i, clip;
    if (t < 0 || t >= FD_NT || (i = m_arr_at(&P.t[t], at)) < 0)
        return;
    clip = P.t[t].arr[i].clip;
    m_arr_del(&P.t[t], i);
    m_arr_put(&P.t[t], bar < 0 ? 0 : bar, len < 1 ? 1 : len, clip);
}
EXPORT void w_arrmode(int on) { q_arr_mode(on); }
EXPORT void w_arrseek(int bar) { q_arr_seek(bar); }
EXPORT void w_arrloop(int a, int n) { P.loop_a = (uint16_t)(a < 0 ? 0 : a), P.loop_n = (uint16_t)(n < 0 ? 0 : n > 999 ? 999 : n); }

/* ------------------------------------------------------------------ a kit's lanes, for the page's lane editor */
/* which sequencer plays a track: 0 STEP, 1 LANES (the page's third, TUMBLE, lives in its audio thread: the clips rest) */
EXPORT void w_seqtype(int t, int type) { if (t >= 0 && t < FD_NT) P.t[t].seq = (uint8_t)(type == SQ_LANES ? SQ_LANES : SQ_STEP); }
/* a clip's sixteen lanes, eight bytes each: its length, speed and direction as they play, whether each is its own
 * (bits 1, 2, 4), its playhead's step + 1 (0: not playing), what its pad holds (0 a sample, 1 a drum synth), and the
 * pitch its pad plays: a drum synth's own note, or a sample's tuning in semitones + 64 */
static uint8_t g_lanes[FD_NLANE * 8];
EXPORT uint8_t *w_lanes(int t, int c)
{
    const fd_track *k = &P.t[t & (FD_NT - 1)];
    const fd_clip *cl = &k->clip[c & (FD_NC - 1)];
    int l;
    for (l = 0; l < FD_NLANE; l++) {
        uint8_t *o = g_lanes + l * 8;
        const fd_lane *q = &cl->lane[l];
        const int step = Q.tr[t].clip == c ? q_lane_step(t, l) : -1;
        o[0] = (uint8_t)m_lane_len(cl, l), o[1] = (uint8_t)m_lane_speed(cl, l), o[2] = (uint8_t)m_lane_dir(cl, l);
        o[3] = (uint8_t)((q->len ? 1 : 0) | (q->speed ? 2 : 0) | (q->dir ? 4 : 0));
        o[4] = (uint8_t)(step < 0 || step > 254 ? 0 : step + 1), o[5] = k->slot[l].src;
        o[6] = k->slot[l].src == SRC_DRUM ? (uint8_t)(k->slot[l].d[DR_PITCH] + 0.5f) : (uint8_t)(64 + (int)floorf((k->slot[l].p[SM_TUNE] - 0.5f) * 48.0f + 0.5f));
        o[7] = 0;
    }
    return g_lanes;
}
/* one thing about a lane: 0 its length (0: the clip's), 1 its speed (-1: the clip's), 2 its direction (-1: the clip's),
 * 3 its hits, spread evenly over its length, 4 the pitch its pad plays (a drum synth's note, a sample's semitones) */
EXPORT void w_lane(int t, int c, int lane, int field, int v)
{
    fd_track *k = &P.t[t & (FD_NT - 1)];
    fd_clip *cl = &k->clip[c & (FD_NC - 1)];
    fd_lane *q = &cl->lane[lane & (FD_NLANE - 1)];
    fd_slot *s = &k->slot[lane & (FD_NLANE - 1)];
    switch (field) {
    case 0: q->len = (uint8_t)(v < 0 ? 0 : v > FD_LANE_MAX ? FD_LANE_MAX : v); break;
    case 1: q->speed = (uint8_t)(v < 0 || v >= FD_NSPEED ? 0 : v + 1); break;
    case 2: q->dir = (uint8_t)(v < 0 || v >= DIR_N ? 0 : v + 1); break;
    case 3: m_lane_euclid(cl, lane, v, 100, k->deflen); break;
    case 4:
        if (s->src == SRC_DRUM)
            s->d[DR_PITCH] = (float)(v < 24 ? 24 : v > 108 ? 108 : v);
        else
            s->p[SM_TUNE] = 0.5f + (float)(v < -24 ? -24 : v > 24 ? 24 : v) / 48.0f;
        return;
    default: return;
    }
    cl->used = 1;
}

/* ------------------------------------------------------------------ a clip's live functions, for the page */
/* what there is to choose from: a line a kind, "NAME|LABEL|min|max" */
EXPORT const char *w_fninfo(void)
{
    int i, at = 0;
    for (i = 0; i < LF_N; i++)
        at += snprintf(w_txt + at, sizeof w_txt - (size_t)at, "%s|%s|%d|%d\n", FD_LF[i].name, FD_LF[i].label, FD_LF[i].min, FD_LF[i].max);
    return w_txt;
}
/* a clip's chain: how many, then four bytes each: kind, switched off, amount (two bytes, signed) */
static uint8_t g_fns[1 + FD_NFN * 4];
EXPORT uint8_t *w_fns(int t, int c)
{
    const fd_clip *cl = &P.t[t & (FD_NT - 1)].clip[c & (FD_NC - 1)];
    int i;
    g_fns[0] = cl->nf;
    for (i = 0; i < FD_NFN; i++) {
        uint8_t *o = g_fns + 1 + i * 4;
        o[0] = cl->fn[i].kind, o[1] = cl->fn[i].off, o[2] = (uint8_t)(cl->fn[i].amt & 255), o[3] = (uint8_t)((cl->fn[i].amt >> 8) & 255);
    }
    return g_fns;
}
/* change the chain: op 0 add a kind (v) at the end, 1 take out the one at i, 2 move i to v, 3 its amount, 4 its power,
 * 5 make it another kind, with that kind's usual amount */
EXPORT int w_fn(int t, int c, int op, int i, int v)
{
    fd_clip *cl = &P.t[t & (FD_NT - 1)].clip[c & (FD_NC - 1)];
    switch (op) {
    case 0: return m_fn_add(cl, v);
    case 1: m_fn_del(cl, i); break;
    case 2: m_fn_move(cl, i, v); break;
    case 3: m_fn_set(cl, i, v); break;
    case 4: if (i >= 0 && i < cl->nf) cl->fn[i].off = (uint8_t)(v == 0); break;
    case 5: if (i >= 0 && i < cl->nf && v > LF_NONE && v < LF_N) cl->fn[i].kind = (uint8_t)v, cl->fn[i].amt = FD_LF[v].def; break;
    default: break;
    }
    return 0;
}

/* ------------------------------------------------------------------ the top bar: the project as a file, undo, record, the key */
char *st_to_text(const fd_project *p, size_t *n);
int st_from_text(fd_project *p, const char *s, size_t n);
static char *g_save;
static size_t g_saven;
static void halt(void)
{
    int t;
    q_play(0);
    for (t = 0; t < FD_NT; t++)
        d_all_off(t);
    Q.abar = 0, Q.rec = 0, Q.arec = 0;
}
/* the project as its file's text: w_save then w_savelen bytes from the pointer it gave */
EXPORT char *w_save(void) { free(g_save); g_saven = 0; g_save = st_to_text(&P, &g_saven); return g_save; }
EXPORT int w_savelen(void) { return g_save ? (int)g_saven : 0; }
/* a project file's text, in a buffer from w_alloc: 1 it is now the project, 0 it was not one and nothing changed */
EXPORT int w_load(char *text, int n)
{
    int ok;
    halt();
    ok = st_from_text(&P, text, (size_t)(n < 0 ? 0 : n));
    free(text);
    if (ok)
        sounds();
    return ok;
}
EXPORT void w_new(void) { halt(); m_project_init(&P); sounds(); }

/* Undo is the core's: a clip as it was. w_mark is called before an edit begins (a press in the clip's part of the
 * page); it keeps the clip only if it has changed since the last time it was kept, so a press that changes nothing
 * leaves no step to undo. */
static uint32_t g_markh[FD_NT][FD_NC];
static uint32_t clip_hash(const fd_clip *c)
{
    const uint8_t *b = (const uint8_t *)c;
    uint32_t h = 2166136261u;
    size_t i;
    for (i = 0; i < sizeof *c; i++)
        h = (h ^ b[i]) * 16777619u;
    return h ? h : 1;
}
EXPORT void w_mark(int t, int c)
{
    uint32_t h;
    if (t < 0 || t >= FD_NT || c < 0 || c >= FD_NC)
        return;
    h = clip_hash(&P.t[t].clip[c]);
    if (h != g_markh[t][c])
        u_push("EDIT", t, c), g_markh[t][c] = h;
}
EXPORT int w_undo(int redo)
{
    const char *w = redo ? u_redo() : u_undo();
    memset(g_markh, 0, sizeof g_markh);
    return w != 0;
}
/* the whole clip: 0 emptied, 1 doubled (its steps again after themselves) */
EXPORT void w_clipop(int t, int c, int op)
{
    fd_clip *cl = &P.t[t & (FD_NT - 1)].clip[c & (FD_NC - 1)];
    w_mark(t, c);
    if (op == 0)
        m_clip_init(cl);
    else if (op == 1)
        m_clip_double(cl);
}
EXPORT void w_rec(int on) { Q.rec = on != 0; }
EXPORT void w_key(int root, int scale) { P.root = (uint8_t)((root % 12 + 12) % 12), P.scale = (uint8_t)((scale % FD_NSCALE + FD_NSCALE) % FD_NSCALE); }
EXPORT const char *w_keynames(void)
{
    int i, at = 0;
    for (i = 0; i < 12; i++)
        at += snprintf(w_txt + at, sizeof w_txt - (size_t)at, "%s%s", i ? "|" : "", FD_NOTE_NAME[i]);
    at += snprintf(w_txt + at, sizeof w_txt - (size_t)at, "\n");
    for (i = 0; i < FD_NSCALE; i++)
        at += snprintf(w_txt + at, sizeof w_txt - (size_t)at, "%s%s", i ? "|" : "", FD_SCALE_NAME[i]);
    return w_txt;
}
EXPORT int w_seqof(int t) { return t >= 0 && t < FD_NT ? P.t[t].seq : 0; }

/* the demo project again, and the metronome */
EXPORT void w_demo(void) { halt(); m_project_init(&P); demo(); sounds(); }
EXPORT void w_metro(int on) { P.metro = (uint8_t)(on != 0); }

/* what each of a track's compressors is letting through now, for their pictures: four numbers, 1 where there is none */
static float g_insgr[FD_NINS];
EXPORT float *w_insgr(int t)
{
    int i;
    for (i = 0; i < FD_NINS; i++)
        g_insgr[i] = x_insert_gain(t & (FD_NT - 1), i);
    return g_insgr;
}

/* ------------------------------------------------------------------ names for clips and scenes; a clip copied */
EXPORT void w_clipname(int t, int c)                    /* from w_namebuf: at most eleven characters; empty takes the name away */
{
    fd_clip *cl = &P.t[t & (FD_NT - 1)].clip[c & (FD_NC - 1)];
    g_name[sizeof cl->name - 1] = 0;
    snprintf(cl->name, sizeof cl->name, "%s", g_name);
    cl->used = 1;
}
EXPORT void w_scenename(int c)
{
    g_name[sizeof P.scene[0] - 1] = 0;
    snprintf(P.scene[c & (FD_NC - 1)], sizeof P.scene[0], "%s", g_name);
}
/* the names the page shows: eight lines of a track's first eight clips, then a line of the first eight scenes, each
 * name ended with "|" */
EXPORT const char *w_cnames(void)
{
    int t, c, at = 0;
    for (t = 0; t <= FD_NT; t++) {
        for (c = 0; c < 8; c++)
            at += snprintf(w_txt + at, sizeof w_txt - (size_t)at, "%s|", t < FD_NT ? P.t[t].clip[c].name : P.scene[c]);
        at += snprintf(w_txt + at, sizeof w_txt - (size_t)at, "\n");
    }
    return w_txt;
}
/* one clip into another slot, which it replaces (kept for undo first) */
EXPORT void w_clipcopy(int t0, int c0, int t1, int c1)
{
    if (t0 < 0 || t0 >= FD_NT || t1 < 0 || t1 >= FD_NT || c0 < 0 || c0 >= FD_NC || c1 < 0 || c1 >= FD_NC || (t0 == t1 && c0 == c1))
        return;
    w_mark(t1, c1);
    P.t[t1].clip[c1] = P.t[t0].clip[c0];
    P.t[t1].clip[c1].used = 1;
}

/* write what the session plays into the arrangement, from the bar the arrangement is on */
EXPORT void w_arrrec(int on) { q_arr_rec(on); }
