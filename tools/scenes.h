/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* The sessions the safety net plays (docs/M0-AUDIT.md, M0b): the recorded-render check (tools/golden.c) and the
 * block-time benchmark (tools/bench.c) both render these, by the commands the page sends (core/cmd.h).
 * A scene is built on a fresh engine, in a process of its own, so nothing rings on from the one before.
 *
 *   demo        the demo's arrangement, all twelve bars and four of tail: what a new visitor hears
 *   everything  every track playing, every engine, four effects a track, all three sends: the heaviest honest load
 *   tail        `everything` for two bars, then stopped: releases and effect tails falling to silence */
#ifndef FD_SCENES_H
#define FD_SCENES_H

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "brackish.h"
#include "badrec.h"
#include "cmd.h"
#include "core.h"

void w_init(void);
float *w_render(int frames);

/* a command, going on with whatever came before it: none of these is a step for undo */
static inline int K(int op, int t, int c, int dv, int a, int b, int d, float v)
{
    const fd_cmd k = { (uint16_t)op, FD_CF_CONT, 0, (int16_t)t, (int16_t)c, (int16_t)dv, -1, a, b, d, v };
    fd_reply r;
    fd_cmd_apply(&k, 0, 0, &r);
    return r.result;
}
#define w_play(on) K(FC_PLAY, -1, -1, -1, on, 0, 0, 0)
#define w_scene(c) K(FC_SCENE, -1, -1, -1, c, 0, 0, 0)
#define w_new() K(FC_PROJECT_NEW, -1, -1, -1, 0, 0, 0, 0)
#define w_demo() K(FC_PROJECT_DEMO, -1, -1, -1, 0, 0, 0, 0)
#define w_bpm(v) K(FC_TEMPO, -1, -1, -1, 0, 0, 0, v)
#define w_master(v) K(FC_MASTER, -1, -1, -1, 0, 0, 0, v)
#define w_toggle(t, c, step, pitch) K(FC_NOTE_TOGGLE, t, c, -1, step, pitch, 0, 0)
#define w_engine(t, engine, preset) K(FC_ENGINE, t, -1, -1, engine, preset, 0, 0)
#define w_insadd(t, at, kind) K(FC_INSERT_ADD, t, -1, -1, at, kind, 0, 0)
#define w_set(t, dv, id, v) K(FC_PARAM_SET, t, -1, dv, id, -1, 0, v)
#define w_lock(t, c, step, id, v) K(FC_PARAM_SET, t, c, DV_SOUND, id, step, 0, v)
#define w_trig(t, c, step, field, v) K(FC_TRIG_SET, t, c, -1, step, field, v, 0)
/* .. on a kit, every pad with a note on the step: under LANES each pad's ratchet, chance and condition are its own
 * (docs/mockups/lanes/NOTES.md), and this scene was made when the step's were every pad's */
static inline void w_trig_pads(int t, int c, int step, int field, int v)
{
    int pd;
    for (pd = 0; pd < FD_NPAD; pd++)
        if (m_pad_note(&P.t[t].clip[c], step, pd) >= 0) {
            const fd_cmd k = { FC_TRIG_SET, FD_CF_CONT, 0, (int16_t)t, (int16_t)c, -1, (int16_t)pd, step, field, v, 0 };
            fd_reply r;
            fd_cmd_apply(&k, 0, 0, &r);
        }
    K(FC_TRIG_SET, t, c, -1, step, field, v, 0);
}
#define w_padsrc(t, pad, src, preset) K(FC_PAD_SOURCE, t, -1, -1, pad, src, preset, 0)
#define w_arrmode(on) K(FC_ARR_MODE, -1, -1, -1, on, 0, 0, 0)
#define w_arrseek(bar) K(FC_ARR_SEEK, -1, -1, -1, bar, 0, 0, 0)
#define w_arrloop(a, n) K(FC_ARR_LOOP, -1, -1, -1, a, n, 0, 0)
#define w_stopall() K(FC_STOP_ALL, -1, -1, -1, 0, 0, 0, 0)

/* return B's REVERB as it was before the rooms (docs/M0-AUDIT.md 780), for the scenes recorded with it */
static inline void w_oldverb(void)
{
    static const float V[8] = { 0.5f, 0.6f, 0.5f, 0.1f, 1, 0, 0, RVM_CLASSIC };
    int k;
    for (k = 0; k < 8; k++)
        w_set(0, DV_RETB, k, V[k]);
}

static void scene_demo(void)
{
    w_demo();
    w_arrloop(0, 0);                                    /* no loop: the whole arrangement, then its tail */
    w_arrmode(1);
    w_arrseek(0);
    w_play(1);
}

static void scene_everything(void)
{
    static const int CHORD[4] = { 0, 7, 12, 15 }, ARP[8] = { 0, 3, 7, 10, 12, 15, 19, 22 }, BELL[4] = { 2, 5, 9, 14 };
    int t, s, k;
    w_new();
    w_bpm(128);
    w_master(0.4f);                                     /* eight full tracks: kept under the ceiling, so levels can be compared */
    w_oldverb();
    w_play(1);                                          /* running, so a note entered below is not also auditioned */
    w_engine(2, EN_FM, 0);
    w_engine(5, EN_PLUCK, 0);
    w_engine(6, EN_SUB, 2);
    w_engine(7, EN_FM, 1);
    for (k = 0; k < 16; k++)                            /* the second kit: every pad a drum synth */
        w_padsrc(4, k, SRC_DRUM, k % 8);
    for (s = 0; s < 16; s++) {
        w_toggle(0, 0, s, 36 + (s * 5) % 16);           /* two pads a step on each kit, every pad used */
        w_toggle(0, 0, s, 36 + (s * 5 + 8) % 16);
        w_toggle(4, 0, s, 36 + (s * 5 + 3) % 16);
        w_toggle(4, 0, s, 36 + (s * 5 + 11) % 16);
        w_toggle(5, 0, s, 48 + ARP[s % 8]);             /* the string: sixteenths */
        if (s % 2 == 0)
            w_toggle(3, 0, s, 48 + (s % 5) * 2);        /* the sampler */
        if (s % 4 == 0)
            for (k = 0; k < 4; k++)                     /* the sub synth: four-note chords */
                w_toggle(1, 0, s, 36 + CHORD[k] + (s == 8 ? 5 : 0));
        else if (s % 2)
            w_toggle(1, 0, s, 48);
    }
    for (k = 0; k < 3; k++) {
        w_toggle(2, 0, 0, 60 + CHORD[k]);               /* FM: chords */
        w_toggle(2, 0, 6, 58 + CHORD[k]);
        w_toggle(2, 0, 10, 63 + CHORD[k]);
        w_toggle(6, 0, 0, 48 + CHORD[k]);               /* the pad */
    }
    for (k = 0; k < 4; k++)
        w_toggle(7, 0, BELL[k], 72 + CHORD[k]);         /* the bell */
    w_trig_pads(0, 0, 3, 2, 4);                         /* ratchets */
    w_trig_pads(0, 0, 11, 2, 3);
    w_trig_pads(4, 0, 7, 2, 2);
    w_lock(1, 0, 4, SY_CUT, 0.9f);                      /* two locks on the sub synth's filter */
    w_lock(1, 0, 12, SY_CUT, 0.2f);
    for (t = 0; t < FD_NT; t++) {
        for (k = 0; k < FD_NINS; k++)                   /* a full chain of effects, every kind somewhere */
            w_insadd(t, k, 1 + (t + k) % 5);            /* the five kinds there were when this was recorded */
        for (k = 0; k < FD_NINS; k++)                   /* (DRIVE's AUTO off, as the DRIVE it was recorded with: docs/mockups/fx/NOTES.md) */
            if (P.t[t].ins[k] == IN_DRIVE)
                w_set(t, DV_OF_SLOT(k), 5, 0);
        for (k = 0; k < 2; k++)                         /* both sends: to return A (the delay) and return B (the reverb) */
            w_set(t, DV_MIX, MX_S1 + k, 0.25f);
    }
    w_scene(0);                                         /* every track's first clip, from the next bar */
}

/* A project file as an earlier build saved it, opened and played: it must sound as it did then. The files are the
 * "everything" scene's project in format 1 (tests/fixtures): as it was, and with two locks on kit steps, which
 * format 1 kept by step and parameter alone; both without sends to the third return, which is gone. Their recordings
 * were made by a build from before the change each one guards. */
static void scene_file(const char *path)
{
    static char buf[1 << 20];
    FILE *f = fopen(path, "rb");
    const size_t n = f ? fread(buf, 1, sizeof buf, f) : 0;
    const fd_cmd k = { FC_PROJECT_LOAD, FD_CF_CONT, 0, -1, -1, -1, -1, 0, 0, 0, 0 };
    fd_reply r;
    if (f)
        fclose(f);
    if (!n || !fd_cmd_apply(&k, buf, (int)n, &r))
        fprintf(stderr, "scenes: %s could not be opened as a project\n", path);
    q_play(1);                                          /* running, with nothing started: as the scene that made the file was */
    w_scene(0);
}
static void scene_v1(void) { scene_file("tests/fixtures/everything.v1.json"); }
static void scene_v1kit(void) { scene_file("tests/fixtures/kitlocks.v1.json"); }

/* a format 2 project whose tracks send only to the third return, which was always the chorus: opened, each such send
 * is a chorus of the track's own, and must sound as the return did */
static void scene_v2chorus(void) { scene_file("tests/fixtures/chorus.v2.json"); }

/* REVERB as it was before its rooms (docs/M0-AUDIT.md 780): on two tracks, one set by hand with steps that lock it, and on
 * return B. Opened now, each is MODE CLASSIC and must sound as it did; recorded by the build before the rooms */
static void scene_v1reverb(void) { scene_file("tests/fixtures/reverb.v1.json"); }

/* Three audio tracks, one in each of LOOP's ways of playing, and a pulse gate (docs/M0-AUDIT.md 20). The sound is made
 * here: two seconds of four notes, each falling away, with a short burst at the front of each. At 100 beats a minute
 * it is not at its own tempo, so REPITCH lowers it, SLICE leaves gaps and FREE runs out before the bar does. */
static void scene_audio(void)
{
    enum { N = 88200 };
    static char blob[24 + sizeof(float) * N];
    static const float NOTE[4] = { 110, 165, 220, 147 };
    float *pcm = (float *)(void *)(blob + 24);
    int i, t;
    for (i = 0; i < N; i++) {
        const int at = i % 22050;
        pcm[i] = 0.2f * sinf(6.2831853f * NOTE[i / 22050] * (float)i / FD_SR) * expf(-(float)at / 9000.0f)
                 + (at < 400 ? 0.2f * sinf(6.2831853f * 1800.0f * (float)at / FD_SR) * expf(-(float)at / 90.0f) : 0);
    }
    snprintf(blob, 24, "FOUR NOTES");
    w_new();
    w_oldverb();
    w_bpm(100);
    w_master(0.4f);
    for (t = 1; t <= 3; t++) {
        const fd_cmd up = { FC_PAD_SAMPLE, FD_CF_CONT, 0, (int16_t)t, -1, -1, -1, 2, 0, 0, 0 };
        K(FC_TRACK_TYPE, t, -1, -1, TY_AUDIO, 0, 0, 0);
        fd_cmd_apply(&up, blob, (int)sizeof blob, 0);
        K(FC_AUDIO_CLIP, t, 0, -1, 0, 2, 0, 0);
        w_set(t, DV_SOUND, LP_MODE, (float)(t - 1));    /* REPITCH, SLICE, FREE */
    }
    K(FC_AUDIO_CLIP, 1, 0, -1, 2, 0, 0, 0.75f);         /* the first plays three of the four notes as its bar */
    w_insadd(1, -1, IN_GATE);
    w_set(2, DV_SOUND, LP_PITCH, 3);
    w_set(2, DV_SOUND, LP_GATE, 0.6f);
    w_set(2, DV_MIX, MX_PAN, 0.2f);
    w_set(3, DV_SOUND, LP_REV, 1);
    w_set(3, DV_MIX, MX_PAN, 0.8f);
    w_set(3, DV_MIX, MX_S2, 0.3f);
    w_play(1);
    w_scene(0);
}

/* Three BRACKISHes (docs/M0-AUDIT.md 755): FISHBOWL over a riff whose steps throw the dice, nudge and take back, with
 * values locked; TIN CAN BAND over a beat, its tanks shaken, fed and dropped; WHALE SONG held under them */
static void scene_brackish(void)
{
    static const int8_t RIFF[9][3] = { { 0, 69, 1 }, { 2, 72, 1 }, { 3, 76, 1 }, { 6, 74, 2 }, { 8, 69, 1 }, { 10, 67, 1 }, { 11, 69, 1 }, { 13, 64, 2 }, { 15, 62, 1 } },
                        BEAT[9][3] = { { 0, 48, 1 }, { 2, 2, 3 }, { 4, 60, 1 }, { 4, 67, 1 }, { 7, 48, 1 }, { 8, 11, 1 }, { 10, 74, 1 }, { 12, 60, 1 }, { 13, 20, 2 } };
    int i;
    w_new();
    w_bpm(104);
    w_engine(1, EN_BRACKISH, 0), w_engine(2, EN_BRACKISH, 3), w_engine(5, EN_BRACKISH, 10);
    for (i = 0; i < 9; i++) {
        K(FC_NOTE_PUT, 1, 0, -1, RIFF[i][0], RIFF[i][1], 84 + 4 * i, (float)(RIFF[i][2] * 24));
        K(FC_NOTE_PUT, 2, 0, -1, BEAT[i][0], BEAT[i][1], 120 - 5 * i, (float)(BEAT[i][2] * 24));
    }
    K(FC_NOTE_PUT, 5, 0, -1, 0, 57, 96, 15 * 24.0f), K(FC_NOTE_PUT, 5, 0, -1, 0, 64, 96, 15 * 24.0f);
    w_lock(1, 0, 0, BK_ONHIT, BKA_DICE), w_lock(1, 0, 6, BK_ONHIT, BKA_NUDGE), w_lock(1, 0, 11, BK_ONHIT, BKA_UNDO);
    w_lock(1, 0, 3, BK_WATER, 0.9f), w_lock(1, 0, 13, BK_MATERIAL, 1), w_lock(2, 0, 8, BK_ONHIT, BKA_NUDGE);
    w_play(1);
    w_scene(0);
}

/* A BAD RECEPTION among seven tracks (docs/M0-AUDIT.md 808): chords, a bass, a lead, a kit, plucks and a glass, eight bars of
 * the needle wandering over them with NOTES at work; a held note, a step that throws and one that nudges, BLEED and a whistle up */
static void scene_badrec(void)
{
    static const int8_t BASS[7][3] = { { 0, 38, 2 }, { 3, 38, 1 }, { 6, 41, 2 }, { 8, 38, 1 }, { 11, 45, 1 }, { 13, 43, 2 }, { 15, 36, 1 } },
                        LEAD[6][3] = { { 0, 74, 1 }, { 3, 77, 1 }, { 5, 79, 2 }, { 9, 81, 1 }, { 12, 77, 2 }, { 14, 74, 1 } },
                        PICK[5][3] = { { 2, 62, 1 }, { 5, 65, 1 }, { 7, 69, 1 }, { 10, 72, 1 }, { 13, 65, 1 } };
    static const int BD[16] = { 1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 1, 0 }, HH[16] = { 0, 0, 1, 0, 0, 0, 1, 0, 0, 0, 1, 1, 0, 0, 1, 0 };
    int i;
    w_new();
    w_bpm(118);
    w_engine(1, EN_SUB, 1), w_engine(2, EN_FM, 2), w_engine(3, EN_JUNE, 0), w_engine(4, EN_PLUCK, 0), w_engine(6, EN_WAVES, 1), w_engine(7, EN_BADREC, 0);
    for (i = 0; i < 16; i++) {
        if (BD[i]) K(FC_NOTE_PUT, 0, 0, -1, i, 0, 112, 24.0f);
        if (HH[i]) K(FC_NOTE_PUT, 0, 0, -1, i, 6, 70 + 2 * i, 12.0f);
    }
    for (i = 0; i < 7; i++) K(FC_NOTE_PUT, 1, 0, -1, BASS[i][0], BASS[i][1], 90 + 4 * i, (float)(BASS[i][2] * 24));
    for (i = 0; i < 6; i++) K(FC_NOTE_PUT, 2, 0, -1, LEAD[i][0], LEAD[i][1], 110 - 6 * i, (float)(LEAD[i][2] * 24));
    for (i = 0; i < 5; i++) K(FC_NOTE_PUT, 4, 0, -1, PICK[i][0], PICK[i][1], 80 + 8 * i, 24.0f);
    K(FC_NOTE_PUT, 3, 0, -1, 0, 50, 80, 7 * 24.0f), K(FC_NOTE_PUT, 3, 0, -1, 0, 57, 80, 7 * 24.0f), K(FC_NOTE_PUT, 3, 0, -1, 8, 53, 88, 7 * 24.0f), K(FC_NOTE_PUT, 6, 0, -1, 4, 69, 76, 9 * 24.0f);
    K(FC_NOTE_PUT, 7, 0, -1, 4, 65, 90, 3 * 24.0f), K(FC_NOTE_PUT, 7, 0, -1, 12, 69, 120, 2 * 24.0f);
    w_lock(7, 0, 8, RX_ONHIT, RXA_DICE), w_lock(7, 0, 14, RX_ONHIT, RXA_NUDGE);
    w_set(7, DV_SOUND, RX_RECEP, 0.35f), w_set(7, DV_SOUND, RX_BLEED, 0.6f), w_set(7, DV_SOUND, RX_DRIFT, 0.5f), w_set(7, DV_SOUND, RX_WHISTLE, 0.5f);
    w_play(1);
    w_scene(0);
}

static void scene_stop(void)
{
    w_stopall();
    w_play(0);
}

typedef struct {
    const char *name;
    void (*start)(void);
    double seconds;             /* how long the recorded-render check plays it */
    void (*mid)(void);          /* done once, mid_at seconds in; 0: nothing */
    double mid_at;
} fd_scene;

static const fd_scene FD_SCENES[] = {
    { "demo", scene_demo, 32.0, 0, 0 },                 /* 16 bars at 120 */
    { "everything", scene_everything, 15.0, 0, 0 },     /* 8 bars at 128 */
    { "tail", scene_everything, 14.0, scene_stop, 5.625 },  /* a bar's wait, two bars, then stopped */
    { "v1", scene_v1, 15.0, 0, 0 },                     /* a format 1 project, opened */
    { "v1kit", scene_v1kit, 8.0, 0, 0 },                /* and one with locks on kit steps */
    { "v2chorus", scene_v2chorus, 8.0, 0, 0 },          /* sends to the old third return, become choruses */
    { "v1reverb", scene_v1reverb, 12.0, 0, 0 },         /* the REVERB from before its rooms */
    { "audio", scene_audio, 12.0, 0, 0 },               /* audio tracks: a bar's wait, then four bars at 100 */
    { "brackish", scene_brackish, 14.0, 0, 0 },         /* a bar's wait, then five bars at 104 */
    { "badrec", scene_badrec, 18.0, 0, 0 },             /* a bar's wait, then eight bars at 118 */
};
#define FD_NSCENES ((int)(sizeof FD_SCENES / sizeof FD_SCENES[0]))

static inline const fd_scene *scene_named(const char *name)
{
    int i;
    for (i = 0; i < FD_NSCENES; i++)
        if (!strcmp(FD_SCENES[i].name, name))
            return &FD_SCENES[i];
    return 0;
}

#endif
