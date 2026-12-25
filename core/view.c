/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* What a client is shown that is not the project itself (the project goes to it as its file's text and then as
 * deltas: cmd.h, store.c). Here are the things that move, which only the engine knows: the clock, playheads and
 * meters (w_state), scopes, the newest voice's envelope, a compressor's grip, a sample's outline; and the lists a
 * client needs once (the commands, the catalog of devices, the names). Nothing here words the project: a client
 * does that itself. The browser shim exports these to the page; a host with a socket sends them. Whoever calls
 * them holds the engine still meanwhile: each answers into a buffer of its own that the next call overwrites. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cmd.h"
#include "core.h"
#include "multi.h"
#include "strum.h"
#include "evil.h"
#include "badrec.h"
#include "brackish.h"
#include "elasti.h"
#include "waves.h"
#include "view.h"

#define EXPORT FD_EXPORT
#define TS 20                   /* numbers a track in w_state */
#define SXS 8                   /* numbers a strip in w_state: return A, return B, the master (part 36, docs/M0-AUDIT.md 237) */
static float g_state[16 + FD_NT * TS + 4 + FD_NT + 3 * SXS];   /* (after the tracks: the master's limiter, 1 when idle: docs/DEVICES-PLAN.md 7.5; the FM-1's row and link (core/fm1.h); the tracks' sounds, six bits each (551); then a count a track of the MIDI it has heard from outside) */
static char w_txt[2048];

EXPORT float w_get(int t, int dv, int id) { return dev_get(t, dv, id); }

/* a step of a clip, on or off for one pitch */

/* the transport and every track, as numbers the page reads back */
/* a track's recording slot (docs/PAGE-CLIPS-SPEC.md 3, docs/M0-AUDIT.md 365), on the number that holds its mute and arm: 4 a slot of it is being
 * recorded into (a new clip, or one that was there), 8 its end waits for the bar line, and 16 times the slot and 1 */
static int rec_bits(int t)
{
    int waits = 0;
    const int c = q_rec_slot(t, &waits);
    return c < 0 ? 0 : 4 + 8 * waits + 16 * (c + 1);
}
EXPORT float *w_state(void)
{
    float *s = g_state;
    const int64_t tk = Q.tick - q_grid0() < 0 ? 0 : Q.tick - q_grid0();     /* the song's place from where Play began (the clock runs on while stopped: docs/M0-AUDIT.md 146); before the first step it is a tick short of zero */
    int t, c;
    s[0] = (float)Q.playing, s[1] = P.bpm, s[2] = (float)(tk / FD_BAR), s[3] = (float)(tk % FD_BAR / (4 * FD_STEP)),
    s[4] = (float)(tk % (4 * FD_STEP) / FD_STEP), s[5] = d_meter(FD_NT), s[6] = (float)d_voices(), s[7] = P.master;
    s[13] = P.root, s[14] = P.scale, s[15] = 0;
    s[16 + FD_NT * TS] = d_limit();
    s[16 + FD_NT * TS + 1] = (float)((fd_host_fm1 ? 1 : 0) + 2 * (fd_fm1_link & 3));   /* the FM-1 control surface: its Setup row, and the host's link to it */
    {   /* the two spare: how often each track's sounds have become others, six bits a track, tracks 1 to 4 on the first, 5 to 8 on the second: a page that
         * keeps an audio clip's peaks (w_peaks) asks again when its track's six bits are others (551). An audio track's alone */
        static uint32_t mark[FD_NT];
        static uint8_t cnt[FD_NT];
        uint32_t w[2] = { 0, 0 };
        for (t = 0; t < FD_NT; t++) {
            const uint32_t m = P.t[t].type == TY_AUDIO ? d_sounds_mark(t) : 0;
            if (m != mark[t])
                mark[t] = m, cnt[t] = (uint8_t)((cnt[t] + 1) & 63);
            w[t / 4] |= (uint32_t)cnt[t] << (t % 4 * 6);
        }
        s[16 + FD_NT * TS + 2] = (float)w[0], s[16 + FD_NT * TS + 3] = (float)w[1];
    }
    for (t = 0; t < FD_NT; t++)
        s[16 + FD_NT * TS + 4 + t] = (float)Q.heard[t];
    for (t = 0; t < 3; t++) {                           /* the strips: their clip playing and the one waiting, the step, the meter, which clips hold
                                                           something (a bit a clip), the level, the pan and the mute (237) */
        float *o = s + 16 + FD_NT * TS + 4 + FD_NT + t * SXS;
        int used = 0;
        for (c = 0; c < FD_NC; c++)
            used |= (P.sclip[t][c].used && !m_clip_empty(&P.sclip[t][c])) << c;
        o[0] = (float)Q.sx[t].clip, o[1] = (float)Q.sx[t].queued, o[2] = (float)Q.sxcur[t], o[3] = t < 2 ? x_ret_meter(t) : d_meter(FD_NT), o[4] = (float)used;
        o[5] = x_mix_at(FD_NT + t, 0) >= 0 ? x_mix_at(FD_NT + t, 0) : t < 2 ? P.rlv[t] : P.master;     /* (where a lock or a lane has it: 815) */
        o[6] = t > 1 ? 0.5f : x_mix_at(FD_NT + t, 1) >= 0 ? x_mix_at(FD_NT + t, 1) : P.rpn[t], o[7] = t < 2 ? (float)(P.rmute >> t & 1) : 0;
    }
    for (c = 0; c < 12; c++)                            /* which of the twelve notes the key holds */
        s[15] += (float)(m_in_scale(60 + c) ? 1 << c : 0);
    /* (256 times the project's colour, 0 to 15, rides on the same number: docs/M0-AUDIT.md 100) */
    /* (.. and 1048576 times the low three bits of how many Record passes had notes that found no room for a clip of their own: q_rec_lost, 617) */
    /* (.. and why the last of those was, q_rec_lost_why, 0 to 3, on number 15, bits 12 and 13, over the twelve notes of the key: read after the count, as it is written before it, so a
     * count that has gone up never comes with an older reason; two lost between two looks: the last one's is enough: 691. 3, a row of the timeline that is full: 813) */
    /* .. and what the host knows of its jacks: 16 it knows its way out, 32 that is its own speaker; 64 it knows its way in, 128 that is its own microphone */
    s[8] = (float)((P.afol != 0) + 2 * Q.rec + 4 * (P.metro ? 1 : 0) + 8 * Q.arec + (rc_jack(0) >= 0 ? 16 : 0) + (rc_jack(0) == 0 ? 32 : 0) + (rc_jack(1) >= 0 ? 64 : 0) + (rc_jack(1) == 0 ? 128 : 0) + 256 * (P.col & 15) + (Q.fill ? 4096 : 0) + 8192 * (P.launch % LAT_N) + 32768 * (P.agrid % 5) + 262144 * (P.azoom & 3) + 1048576 * (q_rec_lost() & 7)), s[9] = (float)(Q.apos / 16), s[10] = (float)P.loop_a, s[11] = (float)P.loop_n, s[12] = q_arr_frac();      /* (the loop in sixteenths) */
    s[15] += (float)(4096 * (q_rec_lost_why() & 3));
    for (t = 0; t < FD_NT; t++) {
        float *o = s + 16 + t * TS;
        int used = 0;
        for (c = 0; c < FD_NC; c++)
            used |= (P.t[t].clip[c].used && !m_clip_empty(&P.t[t].clip[c])) << c;
        o[0] = P.t[t].type, o[1] = Q.tr[t].clip, o[2] = Q.tr[t].queued, o[3] = (float)q_step(t), o[4] = d_meter(t),
        o[5] = (float)used, o[6] = (float)(P.t[t].mute + 2 * (P.arm >> t & 1) + rec_bits(t)), o[7] = x_mix_at(t, 0), o[8] = P.t[t].engine, o[9] = P.t[t].preset,
        o[10] = P.t[t].ins[0], o[11] = P.t[t].ins[1], o[12] = P.t[t].ins[2], o[13] = P.t[t].ins[3], o[14] = P.t[t].off, o[15] = (float)(P.t[t].solo + 2 * (int)(d_missing(t) >> 16)),
        o[16] = x_mix_at(t, 1), o[17] = x_mix_at(t, 2), o[18] = x_mix_at(t, 3), o[19] = (float)(d_missing(t) & 0xFFFF);       /* a bit a place: its sound is missing */
    }
    return g_state;
}



/* notes being recorded onto the timeline (REC_TL; docs/M0-AUDIT.md 721), four numbers: the track, -1 none; the sixteenth it begins at; how long it is so far in
 * sixteenths, the bars begun; 1 waiting for its bar, 2 recording. A page in the browser reads it (S.rtl); a page linked to a host is sent it after everything else */
EXPORT const float *w_rtl(void)
{
    static float m[4];
    q_rtl_now(m);
    return m;
}
/* every kind of device there is, as JSON (registry.c): with it a client words and draws its devices' values itself */
static char *g_cat;
static size_t g_ncat;
EXPORT const char *w_catalog(void)
{
    if (!g_cat)
        g_cat = r_catalog(&g_ncat);
    return g_cat ? g_cat : "{}";
}
EXPORT int w_cataloglen(void) { w_catalog(); return (int)g_ncat; }
void w_catalog_reset(void) { free(g_cat), g_cat = 0, g_ncat = 0; }      /* a kind of device was registered: the catalog is made afresh when next asked for */
/* one value of one kind of device as this core words it, "0..1|value unit": for checking that a client words it the same */
EXPORT const char *w_partext(int type, int id, float v)
{
    const fd_devtype *y = r_type(type);
    const fd_param *q = y ? dev_param(y->dev, id) : 0;
    char num[24], unit[12], spoken[64];
    w_txt[0] = 0;
    if (q) {
        par_text(q, v, num, unit, spoken);
        snprintf(w_txt, sizeof w_txt, "%.4f|%s %s", (double)par_norm(q, v), num, unit);
    }
    return w_txt;
}

/* one field of one step's trig: 0 chance (1..100), 1 condition, 2 ratchet (1..8), 3 function, 4 amount (-32..32) */
/* what the functions and the conditions are called: a line of each, the names parted by "|". Then a line of why TO NEXT strikes the next chord on a
 * track, in the order of NX_* (core.h; the first, that it does not, empty): what is shown under STRIKES, a colon, and what is said (809) */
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
    for (i = 0; i < NX_N; i++)
        at += snprintf(w_txt + at, sizeof w_txt - (size_t)at, "%s%s:%s", i ? "|" : "\n", FD_NX_WORD[i], FD_NX_SAY[i]);
    return w_txt;
}
/* for the pictures: a track's scope (FD_NT: the master's), the sub synth's newest voice, a sample's outline */
static float g_scopebuf[FD_SCOPE], g_live[36];
static uint8_t g_wave[4 + 128];
/* SCOPE's and SPECTRUM's pictures (docs/DEVICES-PLAN.md 10; core/fx.c says what is in them): asked for only while
 * one is on a screen, since asking is what makes it record. 0: no such effect there */
EXPORT const float *w_fxscope(int t, int s) { return x_scope_view(t, s); }
EXPORT const float *w_fxspect(int t, int s, int n) { return x_spectrum_view(t, s, n); }
EXPORT const float *w_fxview(int t, int s, int n) { return x_fx_view(t, s, n); }
EXPORT float *w_scope(int t) { d_scope(t < 0 || t > FD_NT ? FD_NT : t, g_scopebuf); return g_scopebuf; }
/* On a kit or a sampler track the first is the sampler's reading place instead. On an audio track the first three are LOOP's instead: where it is reading (0..1 of the sound, -1 silent), how
 * many seconds the sound of clip c lasts at its own speed, and which clip is the one sounding */
EXPORT float *w_live(int t, int c)
{
    float fl = 0, al = 0;
    const int fs = d_env(t, 0, &fl), as = d_env(t, 1, &al);
    g_live[0] = fs >= 0 ? d_live(t, SY_CUT) : 0, g_live[1] = (float)fs, g_live[2] = fl, g_live[3] = (float)as, g_live[4] = al, g_live[5] = x_gain();
    if (P.t[t].type == TY_KIT || P.t[t].type == TY_SAMPLER)     /* a sampler's first is where its newest note is reading the sound (the chosen pad's): 0..1, -1 none */
        g_live[0] = d_smp_pos(t, m_cur_slot(&P.t[t]));
    if (P.t[t].type == TY_AUDIO) {
        const int au = P.t[t].clip[(c >= 0 && c < FD_NCA ? c : 0)].au;
        g_live[0] = d_loop_pos(t), g_live[1] = au ? (float)d_sample_secs(t, au - 1) : 0, g_live[2] = (float)Q.tr[t].clip;
    }
    {   /* the recorder, whatever is chosen: its state (rec.c: 0 nothing, 1 waiting for its bar, 2 recording, 3 ending at the bar, 4 and 5 being put away),
         * the track and clip it records into (onto the timeline: -1 less the sixteenth it begins at, 593), the seconds so far, the input's level, what it records from */
        const fd_rec *q = rc_get();
        g_live[6] = (float)q->state, g_live[7] = (float)q->t, g_live[8] = (float)(q->c < 0 && q->state != RC_IDLE ? -1 - q->at : q->c), g_live[9] = (float)q->n / FD_SR, g_live[10] = rc_in_peak(), g_live[11] = (float)q->src;
    }
    {   /* what moves a note's values (docs/M0-AUDIT.md 80): the random sources of the track's instrument (a kit's chosen pad's) as its newest note found
         * them, four of them; then how hard the track's newest note was struck, its pitch wheel (a half: at rest), its mod wheel and its pressure */
        const float *rl = md_rolled(t, m_cur_slot(&P.t[t]));
        int i;
        for (i = 0; i < FD_NRND; i++)
            g_live[12 + i] = rl[i];
        for (i = 0; i < XS_N; i++)
            g_live[16 + i] = md_hand(t, i);
    }
    {   /* a kit's chosen pad's layers as they are played (docs/M0-AUDIT.md 82): how hard the pad was last struck (0..1; 0 not yet), which layer CYCLE
         * sounds next (-1: none), then for each of its eight layers how many times it has sounded, counted round in a byte: a layer's light moves
         * when its number does. Two more are kept for later. On another kind of track: nothing */
        const fd_track *k = &P.t[t];
        const int pad = k->pad_sel & (FD_NPAD - 1), kit = k->type == TY_KIT;
        int i;
        g_live[20] = kit ? (float)d_pad_vel(t, pad) / 127.0f : 0, g_live[21] = kit ? (float)d_lay_next(t, pad) : -1;
        for (i = 0; i < FD_NLAY; i++)
            g_live[22 + i] = kit && m_lay_slot(k, pad, i) >= 0 ? (float)d_lay_hits(t, m_lay_slot(k, pad, i)) : 0;
        g_live[30] = g_live[31] = 0;
        if (k->type == TY_SYNTH) {                      /* a synth: its newest note, a second and one more since it began, and since it was let go; 0: not */
            float rel, age = d_note_age(t, &rel);
            g_live[30] = age < 0 ? 0 : age + 1, g_live[31] = rel < 0 ? 0 : rel + 1;
        }
    }
    {   /* each of the instrument's two filters' cutoff as its newest voice hears it, its envelope, key and modulators in it,
         * 0..1 of the cutoff's knob, so its curve morphs (docs/DEVICES-PLAN.md 9.5); -1: no voice sounds, or no such filter.
         * Then its two LFOs' phases, 0..1 (9.6); -1: it has no such LFO, or does not say */
        const fd_dev *d = P.t[t].type == TY_SYNTH && as >= 0 ? dev_of(t, DV_SOUND) : 0;
        int f;
        g_live[32] = g_live[33] = -1;
        g_live[34] = P.t[t].type == TY_SYNTH ? d_lfo_phase(t, 0) : -1, g_live[35] = P.t[t].type == TY_SYNTH ? d_lfo_phase(t, 1) : -1;
        for (f = 0; d && f < 2; f++) {
            const int id = d_filter_id(t, f);
            const fd_param *q = id >= 0 ? dev_param(d, id) : 0;
            if (q && (q->kind == K_CONT || q->max > q->min)) {          /* (a smooth value is kept 0..1; a stepped one in its own numbers) */
                const float u = q->kind == K_CONT ? d_live(t, id) : (d_live(t, id) - q->min) / (q->max - q->min);
                g_live[32 + f] = u < 0 ? 0 : u > 1 ? 1 : u;
            }
        }
    }
    return g_live;
}
/* What the engine costs, for a page's meter (core/meter.c): the mean share of a block, the middle, the 99th of a
 * hundred and the longest of the last ten seconds, the longest ever, blocks past 70% and past all of their time, the
 * most voices, the megabytes of sound held, notes dropped, and the project's reckoned cost against this host's budget
 * (both in tenths of a percent of a block on the Move; a budget of 0: none is set). The shares are 0 on a host that
 * cannot time its blocks, which a page's own engine cannot */
static float g_res[12];
EXPORT float *w_res(void)
{
    const fd_res *q = rm_get();
    g_res[0] = q->load, g_res[1] = q->p50, g_res[2] = q->p99, g_res[3] = q->worst, g_res[4] = q->worst_ever, g_res[5] = (float)q->over70, g_res[6] = (float)q->over100;
    g_res[7] = (float)(q->windows ? q->voices_peak : d_voices()), g_res[8] = q->mem_mb, g_res[9] = (float)q->dropped, g_res[10] = (float)q->cost, g_res[11] = (float)q->budget;
    return g_res;
}
/* The outline of a sound: a kit's chosen pad's, a sampler's, or on an audio track the one clip c plays (nothing:
 * empty). w_wave_in: of the stretch of it between two places, each 0..32767 of the sound, for a picture that has been
 * drawn in close (docs/M0-AUDIT.md 69); a stretch that is none (the end not after the start) is the whole sound */
static float g_w0 = 0, g_w1 = 1;
EXPORT uint8_t *w_wave(int t, int c);
static int g_wplace = -1;               /* an ELASTICAT's outline: of this place of its sixteen, where a page asks for one a step locks (docs/M0-AUDIT.md 111) */
EXPORT void w_wave_place(int place) { g_wplace = place >= 0 && place < EL_POOL ? place : -1; }
EXPORT uint8_t *w_wave_in(int t, int c, int from, int to)
{
    uint8_t *o;
    if (to > from && from >= 0)
        g_w0 = (float)from / 32767.0f, g_w1 = (float)(to > 32767 ? 32767 : to) / 32767.0f;
    o = w_wave(t, c);
    g_w0 = 0, g_w1 = 1;
    return o;
}
EXPORT uint8_t *w_wave(int t, int c)
{
    const int au = P.t[t].type == TY_AUDIO ? P.t[t].clip[(c >= 0 && c < FD_NCA ? c : 0)].au : 1;
    const int slot = P.t[t].type == TY_KIT ? m_cur_slot(&P.t[t]) : P.t[t].type == TY_AUDIO ? (au ? au - 1 : 0) : P.t[t].type == TY_SYNTH && P.t[t].engine == EN_ELASTI ? (g_wplace >= 0 ? g_wplace : el_place(P.t[t].synth)) : 0, n = au ? d_sample_frames(t, slot) : 0;     /* (a kit: the chosen pad's chosen layer. An ELASTICAT: the one of its sounds its SAMPLE value names) */
    int i;
    if (!au) {
        memset(g_wave, 0, sizeof g_wave);
        return g_wave;
    }
    g_wave[0] = (uint8_t)n, g_wave[1] = (uint8_t)(n >> 8), g_wave[2] = (uint8_t)(n >> 16), g_wave[3] = (uint8_t)(n >> 24);
    for (i = 0; i < 128; i++) {
        const float pk = d_sample_peak_in(t, slot, i, 128, g_w0, g_w1);
        g_wave[4 + i] = (uint8_t)(pk >= 1 ? 255 : pk * 255.0f);
    }
    return g_wave;
}

/* Any audio clip's sound as 128 peaks, for the arranger (docs/ARRANGER-FEEDBACK-SPEC.md 4, docs/M0-AUDIT.md 551): clip c of track t, one of the
 * session's or the timeline's own. The columns from first on, n of them, into out (its 128); the sound's frames given back, 0 where the clip has
 * none (no audio track, an empty clip, a sound missing: its columns 0). Asked for a part at a time by a host whose sound is made on the thread
 * that answers: a long sound's columns are read from memory far apart (160) */
int w_peaks_part(int t, int c, int first, int n, uint8_t *out)
{
    const int au = t >= 0 && t < FD_NT && c >= 0 && c < FD_NCA && P.t[t].type == TY_AUDIO ? P.t[t].clip[c].au : 0;
    const int fr = au ? d_sample_frames(t, au - 1) : 0;
    int i;
    for (i = first < 0 ? 0 : first; i < first + n && i < 128; i++) {
        const float pk = fr > 0 ? d_sample_peak_once(t, au - 1, i, 128) : 0;
        out[i] = (uint8_t)(pk >= 1 ? 255 : pk * 255.0f);
    }
    return fr;
}
static uint8_t g_peaks[4 + 128];
EXPORT uint8_t *w_peaks(int t, int c)                  /* whole: the frames (four bytes, least significant first), then the 128, as w_wave's */
{
    const int n = w_peaks_part(t, c, 0, 128, g_peaks + 4);
    g_peaks[0] = (uint8_t)n, g_peaks[1] = (uint8_t)(n >> 8), g_peaks[2] = (uint8_t)(n >> 16), g_peaks[3] = (uint8_t)(n >> 24);
    return g_peaks;
}

#define WVP_CYC 128
#define WVP_STACK 12
#define WVP_PT 64
#define WVP_OSC (5 + WVP_CYC + WVP_STACK * WVP_PT)
EXPORT const float *w_waves(int t);
EXPORT const float *w_strum(int t);
EXPORT const float *w_stshapes(int t);
EXPORT const float *w_evil(int t);
/* the most the instrument's own picture at the end of w_tele can take, in numbers */
#define TELE_DEV_MAX (EV_VIEW > ST_VIEW + ST_NCHORD * ST_NS + ST_NCHORD ? (EV_VIEW > 1 + 2 * WVP_OSC ? EV_VIEW : 1 + 2 * WVP_OSC) : (ST_VIEW + ST_NCHORD * ST_NS + ST_NCHORD > 1 + 2 * WVP_OSC ? ST_VIEW + ST_NCHORD * ST_NS + ST_NCHORD : 1 + 2 * WVP_OSC))
/* what the shape of a note does on a track, for a page (core.h; docs/M0-AUDIT.md 809), a byte each: m_shape_has, m_next_why, m_press_heard. js/model.js reads it, shapeHere */
EXPORT const uint8_t *w_shapehere(int t)
{
    static uint8_t m[3];
    const fd_track *k = &P.t[t & (FD_NT - 1)];
    m[0] = (uint8_t)m_shape_has(k), m[1] = (uint8_t)m_next_why(k), m[2] = (uint8_t)m_press_heard(k);
    return m;
}
/* What moves, for one chosen track and clip, as the block of bytes a host sends a client (plat/net/serve.c). After a
 * type byte (132) and three of padding, all little-endian: 176 numbers of state, 4 of the compressors' grip, the
 * load, 36 of the newest voice (the filters' cutoffs last), the recorder, what moves a note's values and a pad's layers, 12 of what the engine costs, 512 of the track's scope, 512 of the master's, 50 of TUMBLE's picture; then 128 bytes
 * of lanes and 132 of the sample's outline. Nothing of the project is in it. It is made by the thread that makes the
 * sound, which is the only one that may look: no memory is taken. Returns the bytes written, or 0 if out is too small. */
int w_tele(int t, int c, int from, int to, float load, uint8_t *out, int cap)
{
    int at = 4;
    g_wplace = c < 0 ? -1 : ((c >> 8) & 31) - 1;        /* above the clip's number: the place of an ELASTICAT's sixteen whose outline is wanted, and one; none: the one it reads */
    c = c < 0 ? 0 : c & 0xff;
    t = t < 0 ? 0 : t >= FD_NT ? FD_NT - 1 : t, c = c >= FD_NCA ? FD_NCA - 1 : c;
    if (cap < 4 + (int)sizeof(float) * (212 + FD_NINS + 1 + 36 + 12 + 2 * FD_SCOPE + 2 + FD_NBALL * 4) + FD_NLANE * 8 + 132 + 96 + (int)sizeof(float) * EL_VIEW + 4 * FD_NOWV + 4 + FD_NMFX * FD_ZMON + FD_NMFX * FD_ZVIEW + FD_NMOD * FD_MOVIEW + 4 + (int)sizeof(float) * TELE_DEV_MAX)
        return 0;
    out[0] = 132, out[1] = out[2] = out[3] = 0;
#define F(src, n) memcpy(out + at, src, sizeof(float) * (n)), at += (int)sizeof(float) * (n)
    F(w_state(), 212);                                  /* (16, eight tracks of 20, the master's limiter and three spare, the MIDI heard a track; then 8 a strip: their clips over the link too, 240) */
    F(w_insgr(t), FD_NINS);
    F(&load, 1);
    F(w_live(t, c), 36);
    F(w_res(), 12);
    F(w_scope(t), FD_SCOPE);
    F(w_scope(FD_NT), FD_SCOPE);
    F(w_tumble(t), 2 + FD_NBALL * 4);
#undef F
    memcpy(out + at, w_lanes(t, c), FD_NLANE * 8), at += FD_NLANE * 8;
    memcpy(out + at, w_wave_in(t, c, from, to), 132), at += 132;
    g_wplace = -1;
    memcpy(out + at, w_multi(t), 96), at += 96;         /* MULTI's picture: 24 numbers */
    memcpy(out + at, w_elasti(t), sizeof(float) * EL_VIEW), at += (int)sizeof(float) * EL_VIEW;        /* ELASTICAT's */
    memcpy(out + at, w_now(t), 4 * FD_NOWV), at += 4 * FD_NOWV;        /* what is played */
    {                                                   /* each MONITOR in the track's MIDI effects, last (docs/DEVICES-PLAN.md 2.6): a byte of which places hold one, three of padding, then each one's list (FD_ZMON) */
        const uint8_t *m = w_monitor(t);
        int i;
        memcpy(out + at, m, 4), at += 4;
        for (i = 0; i < FD_NMFX; i++)
            if (m[0] >> i & 1)
                memcpy(out + at, m + 4 + i * FD_ZMON, FD_ZMON), at += FD_ZMON;
    }
    memcpy(out + at, w_zview(t), FD_NMFX * FD_ZVIEW), at += FD_NMFX * FD_ZVIEW;      /* what each MIDI effect that plays by itself is doing, after them */
    memcpy(out + at, w_modview(t), FD_NMOD * FD_MOVIEW), at += FD_NMOD * FD_MOVIEW;  /* and each modulator (docs/DEVICES-PLAN.md 1.2) */
    {   /* last, the track's instrument's own picture, for the ones whose picture is the engine's (docs/DEVICES-PLAN.md 9.4:
         * without it a page linked to a host drew EVIL GENIUS, STRUM and WAVES still): a byte saying whose (0 none,
         * 1 EVIL GENIUS, 2 STRUM, 3 WAVES), three that say what a note's shape does on the track (w_shapehere; padding, all 0, until 809), then its
         * numbers as the page's own engine gives them */
        const fd_track *k = &P.t[t];
        const int kind = k->type != TY_SYNTH ? 0 : k->engine == EN_EVIL ? 1 : k->engine == EN_STRUM ? 2 : k->engine == EN_WAVES ? 3 : 0;
        out[at] = (uint8_t)kind, memcpy(out + at + 1, w_shapehere(t), 3), at += 4;
        if (kind == 1)
            memcpy(out + at, w_evil(t), sizeof(float) * EV_VIEW), at += (int)sizeof(float) * EV_VIEW;
        else if (kind == 2) {
            memcpy(out + at, w_strum(t), sizeof(float) * ST_VIEW), at += (int)sizeof(float) * ST_VIEW;
            memcpy(out + at, w_stshapes(t), sizeof(float) * (ST_NCHORD * ST_NS + ST_NCHORD)), at += (int)sizeof(float) * (ST_NCHORD * ST_NS + ST_NCHORD);
        } else if (kind == 3)
            memcpy(out + at, w_waves(t), sizeof(float) * (1 + 2 * WVP_OSC)), at += (int)sizeof(float) * (1 + 2 * WVP_OSC);
    }
    return at;
}

/* After w_tele, the effects' pictures a page linked to a host has on its screen (WIDTH, SCOPE, SPECTRUM, UTILITY, EQ 8:
 * without them those panels stood still on the Move's page). A count, then each: its slot, how many numbers, the
 * numbers, as x_fx_view gives them to the page's own engine. One that does not fit is sent with none. */
EXPORT const uint32_t *w_snow(int s);
const uint8_t *w_modview(int t);
int w_tele_fx(int t, int nfx, const int *slot, const int *n, uint8_t *out, int cap)
{
    int32_t h[2];
    int at = 4, i, got = 0;
    const int strip = t >= FD_PT_STRIP(0) && t <= FD_PT_STRIP(2);      /* a strip chosen in the page: its places' pictures, and after them its locked values (w_snow; 240) */
    if (cap < 4)
        return 0;
    for (i = 0; i < nfx; i++) {
        const float *v = (slot[i] >= 0 && slot[i] < FD_NINS) || slot[i] == BK_SLOT || slot[i] == BK_SLOT_ALL || slot[i] == RX_SLOT ? x_fx_view(t, slot[i], n[i]) : 0;
        int k = v ? (int)v[0] : 0;
        if (at + 8 > cap)
            break;
        if (at + 8 + k * 4 > cap)
            k = 0;
        h[0] = slot[i], h[1] = k;
        memcpy(out + at, h, 8), at += 8;
        if (k > 0)
            memcpy(out + at, v + 1, sizeof(float) * (size_t)k), at += (int)sizeof(float) * k;
        got++;
    }
    h[0] = got;
    memcpy(out, h, 4);
    if (strip && at + 4 * FD_NOWV <= cap)
        memcpy(out + at, w_snow(t - FD_PT_STRIP(0)), 4 * FD_NOWV), at += 4 * FD_NOWV;
    if (strip && at + FD_NMOD * FD_MOVIEW + FD_NRND <= cap)      /* .. and what its modulators and its random sources are doing (248) */
        memcpy(out + at, w_modview(FD_NT + t - FD_PT_STRIP(0)), FD_NMOD * FD_MOVIEW + FD_NRND), at += FD_NMOD * FD_MOVIEW + FD_NRND;
    return at;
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


/* ------------------------------------------------------------------ for the page's clip editor, browser and names */
/* a track's name, from w_namebuf: at most eleven characters */


/* a note of a clip, found by its step and pitch: a new velocity, a new length in steps, or both; under 0 leaves one
 * as it is. pitch under 0: every note on the step, which is how a velocity lane sets a step */

/* a clip's length in steps: its pages grow to hold it, and notes past the end stay where they are, unheard */

/* one of the built-in samples into a sampler or a kit's pad: 0 to 15 the kit's sounds, 16 the sampler's own */

/* move or resize the item that covers a bar: taken out, then laid down again at its new place */

/* ------------------------------------------------------------------ a kit's lanes, for the page's lane editor */
/* which sequencer plays a track: 0 STEP, 1 LANES (the page's third, TUMBLE, lives in its audio thread: the clips rest) */
/* a clip's sixteen lanes, eight bytes each: its length, speed and direction as they play, whether each is its own
 * (bits 1, 2, 4), its playhead's step + 1 (0: not playing), what its pad holds (0 a sample, 1 a drum synth), and the
 * pitch its pad plays: a drum synth's own note, or a sample's tuning in semitones + 64, and a count of its pad's strikes */
static uint8_t g_lanes[FD_NLANE * 8];
EXPORT uint8_t *w_lanes(int t, int c)
{
    const fd_track *k = &P.t[t & (FD_NT - 1)];
    const fd_clip *cl = &k->clip[(c >= 0 && c < FD_NCA ? c : 0)];
    int l;
    for (l = 0; l < FD_NLANE; l++) {
        uint8_t *o = g_lanes + l * 8;
        const fd_lane *q = &cl->lane[l];
        const int step = Q.tr[t].clip == c ? q_lane_step(t, l) : -1;
        o[0] = (uint8_t)m_lane_len(cl, l), o[1] = (uint8_t)m_lane_speed(cl, l), o[2] = (uint8_t)m_lane_dir(cl, l);
        o[3] = (uint8_t)((q->len ? 1 : 0) | (q->speed ? 2 : 0) | (q->dir ? 4 : 0));
        o[4] = (uint8_t)(step < 0 || step > 254 ? 0 : step + 1), o[5] = k->slot[l].src;
        o[6] = k->slot[l].src == SRC_DRUM ? (uint8_t)(k->slot[l].d[DR_PITCH] + 0.5f) : (uint8_t)(64 + (int)floorf((k->slot[l].p[SM_TUNE] - 0.5f) * 48.0f + 0.5f));
        o[7] = (uint8_t)d_pad_hits(t, l);               /* how many times its pad has been struck: a page lights the pad when this moves */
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
/* change the chain: op 0 add a kind (v) at the end, 1 take out the one at i, 2 move i to v, 3 its amount, 4 its power,
 * 5 make it another kind, with that kind's usual amount */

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
/* TUMBLE's picture for a track: the polygon's angle, how many notes, then x, y, pitch and whether it is sounding for each of twelve */
EXPORT const float *w_tumble(int t) { return q_tumble(t & (FD_NT - 1)); }
/* MULTI's picture (docs/M0-AUDIT.md 101), 24 numbers: how it stands (MU_*), its regions, its recordings, how many are
 * read so far, how many are read from the disk as they play, how many are missing, its lowest and its highest key that
 * plays; then the keys that sound now, sixteen to a number; then the keys that play anything, the same way */
/* what is played on a track's devices (core.h, d_now_view): FD_NOWV words */
EXPORT const uint32_t *w_snow(int s)                    /* a strip's effects' values as its clip's locks play them, as w_now a track's (239) */
{
    static uint32_t m[FD_NOWV];
    x_snow(s, m, FD_NOWV);
    return m;
}
EXPORT const uint32_t *w_now(int t)
{
    static uint32_t m[FD_NOWV];
    d_now_view(t & (FD_NT - 1), m);
    return m;
}
/* the MONITORs among a track's MIDI effects (docs/DEVICES-PLAN.md 2.6): byte 0 a bit for each place that holds one,
 * three of padding, then FD_NMFX lists of FD_ZMON bytes (core.h, z_monitor), one for each place, zero where none is */
EXPORT const uint8_t *w_monitor(int t)
{
    static uint8_t m[4 + FD_NMFX * FD_ZMON];
    int i;
    m[0] = 0;
    for (i = 0; i < FD_NMFX; i++)
        if (z_monitor(t & (FD_NT - 1), i, m + 4 + i * FD_ZMON))
            m[0] |= (uint8_t)(1u << i);
        else
            memset(m + 4 + i * FD_ZMON, 0, FD_ZMON);
    return m;
}
/* what each of a track's MIDI effects that plays by itself is doing (core.h, z_view): FD_NMFX of FD_ZVIEW bytes */
EXPORT const uint8_t *w_zview(int t)
{
    static uint8_t m[FD_NMFX * FD_ZVIEW];
    int i;
    for (i = 0; i < FD_NMFX; i++)
        z_view(t & (FD_NT - 1), i, m + i * FD_ZVIEW);
    return m;
}
/* what each of a track's modulators is doing (core.h, mods_view): FD_NMOD of FD_MOVIEW bytes */
EXPORT const uint8_t *w_modview(int t)
{
    static uint8_t m[FD_NMOD * FD_MOVIEW + FD_NRND];
    int i;
    for (i = 0; i < FD_NMOD; i++)
        mods_view(t >= FD_NT && t < FD_NT + 3 ? t : t & (FD_NT - 1), i, m + i * FD_MOVIEW);     /* (FD_NT + s: a strip's, 248) */
    for (i = 0; i < FD_NRND; i++)                       /* .. then, a strip's, its random sources now, 0..255 (248) */
        m[FD_NMOD * FD_MOVIEW + i] = (uint8_t)(t >= FD_NT && t < FD_NT + 3 ? (int)(md_far_rnd(t, i) * 255.0f + 0.5f) : 0);
    return m;
}
/* ELASTICAT's picture (elasti.h, el_view): where it reads its sound, the stretch it plays, its slices and its grains */
EXPORT const float *w_elasti(int t)
{
    static float m[EL_VIEW];
    el_view(t & (FD_NT - 1), m);
    return m;
}
/* WAVES' picture (waves.h, wv_view): for each oscillator its table, the position and warp it reads now (the newest
 * voice's, or the track's values when nothing sounds), its frames, whether a voice sounds, then the cycle it reads
 * (WVP_CYC points) and WVP_STACK frames across the table (WVP_PT points each), for the stack. 1 + 2 * WVP_OSC in all */
EXPORT const float *w_waves(int t)
{
    static float m[1 + 2 * WVP_OSC];
    float vw[WV_VIEW];
    const int tt = t & (FD_NT - 1), on = wv_view(tt, vw) && vw[0] > 0;
    int o, k;
    memset(m, 0, sizeof m);
    if (P.t[tt].type != TY_SYNTH || P.t[tt].engine != EN_WAVES)
        return m;
    m[0] = 1;
    for (o = 0; o < 2; o++) {
        float *q = m + 1 + o * WVP_OSC;
        const float *sy = P.t[tt].synth + o * WV_OSCN;
        const int tab = on ? (int)vw[1 + 4 * o] : (int)sy[WV_TAB];
        const int nf = wv_frames(tt, tab);
        q[0] = (float)tab, q[1] = on ? vw[2 + 4 * o] : sy[WV_POS], q[2] = on ? vw[3 + 4 * o] : sy[WV_AMT], q[3] = (float)nf, q[4] = (float)on;
        if (!nf)
            continue;
        wv_cycle(tt, tab, q[1], q + 5, WVP_CYC);
        for (k = 0; k < WVP_STACK; k++)
            wv_cycle(tt, tab, (float)k / (float)(WVP_STACK - 1), q + 5 + WVP_CYC + k * WVP_PT, WVP_PT);
    }
    return m;
}
/* every table's picture for WAVES' large view: its middle frame in WVP_TH points, or the first one 9 where it is not
 * made yet (a built-in one is made when it is chosen; a pad's sound when that place holds one) */
#define WVP_TH 32
EXPORT const float *w_wthumbs(int t)
{
    static float m[WV_NTAB * WVP_TH];
    static int made;                                    /* the built-in ones' pictures are drawn once, a few a call */
    int k, n = 0;
    if (P.t[t & (FD_NT - 1)].type != TY_SYNTH || P.t[t & (FD_NT - 1)].engine != EN_WAVES)
        return m;
    for (k = 0; k < WV_NBUILT; k++)
        if (k >= made)
            m[k * WVP_TH] = 9;
    for (; made < WV_NBUILT && n < 4; made++, n++)
        wv_thumb_built(made, 0.5f, m + made * WVP_TH, WVP_TH);
    for (k = WV_NBUILT; k < WV_NTAB; k++)
        if (!wv_thumb(t & (FD_NT - 1), k, 0.5f, m + k * WVP_TH, WVP_TH))
            m[k * WVP_TH] = 9;
    return m;
}
/* STRUM's picture (strum.h, st_view): the chord the strings follow and its shape, then each string's note, fret,
 * how loud it rings, a pluck just now, and ST_VPTS points of it as it moves. ST_VIEW in all */
EXPORT const float *w_strum(int t)
{
    static float m[ST_VIEW];
    st_view(t & (FD_NT - 1), m);
    return m;
}
/* every chord's shape on STRUM's neck as it is tuned now, for the large view's chord table: ST_NS frets above the
 * capo a chord (-1 not played), then [ST_NCHORD * ST_NS] which of them a hand has edited (1) or not (0). Found again
 * only when the tuning, the capo, the hand or an edit changes */
EXPORT const float *w_stshapes(int t)
{
    static float m[ST_NCHORD * ST_NS + ST_NCHORD];
    static float was[3 + ST_NS];
    static int16_t wasb[ST_BLOB];
    static int wast = -1;
    const fd_track *k = &P.t[t & (FD_NT - 1)];
    float now[3 + ST_NS];
    int c, s;
    if (k->type != TY_SYNTH || k->engine != EN_STRUM)
        return m;
    now[0] = k->synth[ST_TUNING], now[1] = k->synth[ST_CAPO], now[2] = k->synth[ST_HAND];     /* (made again only when what a shape is found by changes: not for every knob turned, which the page asks about while it is dragged) */
    for (s = 0; s < ST_NS; s++)
        now[3 + s] = k->synth[ST_OWN0 + s];
    if (wast == (t & (FD_NT - 1)) && !memcmp(was, now, sizeof was) && !memcmp(wasb, k->sblob, sizeof wasb))
        return m;
    wast = t & (FD_NT - 1), memcpy(was, now, sizeof was), memcpy(wasb, k->sblob, sizeof wasb);
    for (c = 0; c < ST_NCHORD; c++) {
        int8_t f[ST_NS];
        st_shape(k->sblob, k->synth, c, f);
        for (s = 0; s < ST_NS; s++)
            m[c * ST_NS + s] = f[s];
        m[ST_NCHORD * ST_NS + c] = st_edited(k->sblob, k->synth, c) >= 0;
    }
    return m;
}
/* EVIL GENIUS's picture (evil.h, ev_view): whether it sounds, its frames, its notes, CLOCK, the newest voice's note;
 * each PAL modulator's frames about now; the chip's registers as the newest voice wrote them and how long ago each
 * changed; the sound leaving the chip; the room under the machine (docs/DEVICES-PLAN.md 7.3): the frame clock, the
 * beat, the newest keys' pitches with when each began and ended, and the room worked out from them (ev_room). EV_VIEW
 * in all (385: the page reads it at fixed places, web/js/worklet.js and main.js) */
EXPORT const float *w_evil(int t)
{
    static float m[EV_VIEW];
    ev_view(t & (FD_NT - 1), m);
    return m;
}
/* the hash of a note of preset k on a device of its own (evil.c ev_selftest): the page's check gives it as the Move does */
EXPORT unsigned w_evilhash(int k) { return ev_selftest(k); }
EXPORT const float *w_multi(int t)
{
    static float m[24];
    static unsigned seen = ~0u;
    static int of = -1;
    const mu_info *q;
    uint8_t keys[16];
    int i;
    t &= FD_NT - 1;
    q = mu_about(t);
    m[0] = (float)q->state, m[1] = (float)q->nreg, m[2] = (float)q->nsmp, m[3] = (float)q->done, m[4] = (float)q->streamed, m[5] = (float)q->missing,
    m[6] = (float)q->lokey, m[7] = (float)q->hikey;
    mu_sounding(t, keys);
    for (i = 0; i < 8; i++)
        m[8 + i] = (float)(keys[i * 2] | keys[i * 2 + 1] << 8);
    if (seen != q->serial || of != t) {                 /* which keys play changes only when another instrument is read */
        seen = q->serial, of = t;
        for (i = 0; i < 8; i++) {
            int k, bits = 0;
            for (k = 0; k < 16; k++)
                bits |= mu_key_plays(t, i * 16 + k) << k;
            m[16 + i] = (float)bits;
        }
    }
    return m;
}

/* ZONES' picture (docs/DEVICES-PLAN.md 4): the zone that last began to sound (-1 none), the zones sounding now (two
 * halves of 32 bits), the mark of its sounds as the engine has them read, and how many times a zone has begun (a
 * change: one began, the same or another) */
EXPORT const int32_t *w_zones(int t)
{
    static int32_t m[5];
    uint64_t z;
    t &= FD_NT - 1;
    z = mu_zone_sounding(t);
    m[0] = mu_zone_last(t), m[1] = (int32_t)(uint32_t)z, m[2] = (int32_t)(uint32_t)(z >> 32), m[3] = (int32_t)mu_zones_sig(t), m[4] = (int32_t)mu_zone_count(t);
    return m;
}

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

/* one clip into another slot, which it replaces (kept for undo first) */

/* write what the session plays into the arrangement, from the bar the arrangement is on */
