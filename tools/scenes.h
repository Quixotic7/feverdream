/* SPDX-License-Identifier: MPL-2.0 */
/* The sessions the safety net plays (docs/M0-AUDIT.md, M0b): the recorded-render check (tools/golden.c) and the
 * block-time benchmark (tools/bench.c) both render these, through the same calls the page makes (plat/web/web.c).
 * A scene is built on a fresh engine, in a process of its own, so nothing rings on from the one before.
 *
 *   demo        the demo's arrangement, all twelve bars and four of tail: what a new visitor hears
 *   everything  every track playing, every engine, four effects a track, all three sends: the heaviest honest load
 *   tail        `everything` for two bars, then stopped: releases and effect tails falling to silence */
#ifndef FD_SCENES_H
#define FD_SCENES_H

#include <string.h>

#include "core.h"

void w_init(void);
float *w_render(int frames);
void w_play(int on);
void w_scene(int c);
void w_new(void);
void w_demo(void);
void w_bpm(float bpm);
void w_master(float v);
void w_toggle(int t, int c, int step, int pitch);
void w_engine(int t, int engine, int preset);
int w_insadd(int t, int at, int kind);
void w_set(int t, int dv, int id, float v);
void w_lockstep(int c, int step);
void w_trig(int t, int c, int step, int field, int v);
void w_padsrc(int t, int pad, int src, int preset);
void w_arrmode(int on);
void w_arrseek(int bar);
void w_arrloop(int a, int n);
void w_stopall(void);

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
    w_trig(0, 0, 3, 2, 4);                              /* ratchets */
    w_trig(0, 0, 11, 2, 3);
    w_trig(4, 0, 7, 2, 2);
    w_lockstep(0, 4);                                   /* two locks on the sub synth's filter */
    w_set(1, DV_SOUND, SY_CUT, 0.9f);
    w_lockstep(0, 12);
    w_set(1, DV_SOUND, SY_CUT, 0.2f);
    w_lockstep(0, -1);
    for (t = 0; t < FD_NT; t++) {
        for (k = 0; k < FD_NINS; k++)                   /* a full chain of effects, every kind somewhere */
            w_insadd(t, k, 1 + (t + k) % (IN_N - 1));
        for (k = 0; k < 3; k++)
            w_set(t, DV_MIX, MX_S1 + k, 0.25f);
    }
    w_scene(0);                                         /* every track's first clip, from the next bar */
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
