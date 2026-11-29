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

#include "cmd.h"
#include "core.h"

#define EXPORT __attribute__((used, visibility("default")))

/* Everything that changes the project comes in as a command (core/cmd.h): the 32-byte record is written at w_cmdbuf,
 * its blob if it has one at w_blob(n), then w_cmd. The reply is kept where w_reply points until the next one. What is
 * left below is what the page reads back to draw from. */
static fd_cmd g_cmd;
static fd_reply g_reply;
static void *g_blob;
static int g_blobcap;
EXPORT fd_cmd *w_cmdbuf(void) { return &g_cmd; }
EXPORT void *w_blob(int n)
{
    if (n > g_blobcap) {
        free(g_blob);
        g_blob = malloc((size_t)n + 4);
        g_blobcap = g_blob ? n : 0;
    }
    return g_blob;
}
EXPORT int w_cmd(const fd_cmd *k, const void *blob, int nblob) { return fd_cmd_apply(k, blob, nblob, &g_reply); }
EXPORT const fd_reply *w_reply(void) { return &g_reply; }
EXPORT unsigned w_rev(void) { return fd_rev(); }
/* what changed since this was last asked, as text for a client's copy of the project (core/store.c): 0 when nothing
 * did; else w_deltalen bytes from the pointer it gave */
static char *g_delta;
static size_t g_deltan;
EXPORT char *w_delta(void) { free(g_delta); g_deltan = 0; g_delta = fd_delta_text(&g_deltan); return g_delta; }
EXPORT int w_deltalen(void) { return g_delta ? (int)g_deltan : 0; }

/* what the left-out parts of the core would have supplied */
void fd_host_sounds(void);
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

/* every pad's sound, from what the project says it holds: one of the built-in samples, or a drum synth. A sample that
 * came from a file is not in the project, so its pad falls back to the built-in one */
void fd_host_sounds(void)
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
            else if (keep[0] && strncmp(keep, "builtin:", 8))
                memcpy(P.t[t].slot[s].path, keep, sizeof keep);     /* a sound this engine does not hold: the built-in one
                                                                       plays, and the project goes on naming the missing one */
        }
        Q.tr[t].clip = -1, Q.tr[t].queued = -1;
    }
}
EXPORT void w_init(void)
{
    m_project_init(&P);
    m_demo();
    d_init();
    q_init();
    fd_host_sounds();
}

EXPORT float *w_render(int frames)
{
    if (frames > 128)
        frames = 128;
    q_process(g_out, g_out + 128, frames);
    return g_out;
}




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

EXPORT float w_get(int t, int dv, int id) { return dev_get(t, dv, id); }

/* a step of a clip, on or off for one pitch */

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
/* a track's chain of effects: swap the one at a place for another kind (0 takes it out), add one at a place, move one */
/* a device's power: which 0 the sequencer, 1 the sound, 2 and up the effects in order */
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
/* a sample from the page: w_alloc a buffer, fill it, write the name at w_namebuf, then w_sample */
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

/* every command, a line each: "number|NAME" (core/cmd.def) */
EXPORT const char *w_cmds(void)
{
    int i, at = 0;
    for (i = 0; i < FC_END; i++)
        if (fd_cmd_name(i))
            at += snprintf(w_txt + at, sizeof w_txt - (size_t)at, "%d|%s\n", i, fd_cmd_name(i));
    return w_txt;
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

/* a clip's length in steps: its pages grow to hold it, and notes past the end stay where they are, unheard */

/* one of the built-in samples into a sampler or a kit's pad: 0 to 15 the kit's sounds, 16 the sampler's own */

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
/* move or resize the item that covers a bar: taken out, then laid down again at its new place */

/* ------------------------------------------------------------------ a kit's lanes, for the page's lane editor */
/* which sequencer plays a track: 0 STEP, 1 LANES (the page's third, TUMBLE, lives in its audio thread: the clips rest) */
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

/* ------------------------------------------------------------------ the top bar: the project as a file, undo, record, the key */
static char *g_save;
static size_t g_saven;
/* the project as its file's text: w_save then w_savelen bytes from the pointer it gave */
EXPORT char *w_save(void) { free(g_save); g_saven = 0; g_save = st_to_text(&P, &g_saven); return g_save; }
EXPORT int w_savelen(void) { return g_save ? (int)g_saven : 0; }
/* a project file's text, in a buffer from w_alloc: 1 it is now the project, 0 it was not one and nothing changed */

/* Undo is the core's: a clip as it was. w_mark is called before an edit begins (a press in the clip's part of the
 * page); it keeps the clip only if it has changed since the last time it was kept, so a press that changes nothing
 * leaves no step to undo. */
/* the whole clip: 0 emptied, 1 doubled (its steps again after themselves) */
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

/* write what the session plays into the arrangement, from the bar the arrangement is on */
