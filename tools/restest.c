/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* Checks of what the engine costs (core/meter.c, docs/M0-AUDIT.md 32): the figures worked out of block times, the
 * project's reckoned cost, and the refusal of a device past a host's budget. The block times here are made up, so
 * that the figures expected of them are known; how long a block really takes is the benchmark's business
 * (tools/bench.c) and the Move's own readings. */
#define _GNU_SOURCE
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "scenes.h"

float *w_res(void);

static int failed;
static char d[500];
static void ok(const char *name, int pass, const char *detail)
{
    printf("%s %s%s%s\n", pass ? "ok  " : "FAIL", name, detail && detail[0] ? "  " : "", detail ? detail : "");
    failed += !pass;
}
static char g_why[64];
static int C(int op, int t, int c, int a, int b, int dd, float v)
{
    const fd_cmd k = { (uint16_t)op, 0, 0, (int16_t)t, (int16_t)c, -1, -1, a, b, dd, v };
    fd_reply r;
    const int done = fd_cmd_apply(&k, 0, 0, &r);
    snprintf(g_why, sizeof g_why, "%s", r.err);
    return done ? r.result : -1000;
}

int main(void)
{
    const fd_res *q;

    /* ---- the figures of a window of block times */
    {
        int i;
        w_init();
        w_new();
        for (i = 0; i < 3445; i++)                      /* ten seconds of blocks: most take 500 microseconds of 2902, forty take 1500, five take 2500 */
            rm_block(i % 689 == 0 ? 2500 : i % 86 == 1 ? 1500 : 500, 2902);
        q = rm_get();
        snprintf(d, sizeof d, "the middle block %.2f%% of its time (500 us is 17.2%%), the 99th of a hundred %.2f%% (1500 us is 51.7%%), the longest %.2f%% (2500 us is 86.1%%), the mean %.2f%%; %u past 70%%, %u past all of it, of %u",
                 q->p50 * 100, q->p99 * 100, q->worst * 100, q->load * 100, (unsigned)q->over70, (unsigned)q->over100, (unsigned)q->blocks);
        ok("a window of block times gives its middle, its 99th of a hundred and its longest", fabsf(q->p50 - 0.175f) < 1e-4f && fabsf(q->p99 - 0.525f) < 1e-4f && fabsf(q->worst - 0.8615f) < 1e-3f && q->over70 == 5
           && q->over100 == 0 && q->blocks == 3445 && q->windows == 1 && fabsf(q->load - 0.1775f) < 0.003f, d);
        for (i = 0; i < 3445; i++)
            rm_block(300, 2902);
        q = rm_get();
        snprintf(d, sizeof d, "a quiet window after it: the 99th %.2f%%, the longest of the window %.2f%%, the longest ever still %.2f%%", q->p99 * 100, q->worst * 100, q->worst_ever * 100);
        ok("each window is its own, and the longest ever is kept", fabsf(q->p99 - 0.1125f) < 1e-4f && q->worst < 0.11f && fabsf(q->worst_ever - 0.8615f) < 1e-3f && q->windows == 2, d);
    }

    /* ---- what a project is reckoned at */
    {
        int c0, c1, c2, c3, c4, ce;
        w_init();
        w_new();
        c0 = rm_get()->cost;
        w_insadd(1, -1, IN_REVERB);                     /* a medium effect */
        c1 = rm_get()->cost;
        w_insadd(1, -1, IN_FILTER);                     /* a light one */
        c2 = rm_get()->cost;
        C(FC_DEVICE_POWER, 1, -1, 2, 0, 0, 0);          /* the reverb switched off */
        c3 = rm_get()->cost;
        C(FC_PAD_SOURCE, 0, -1, 4, SRC_DRUM, 0, 0);     /* a kit's pad from a sampled sound (light) to a drum synth (medium): a quarter of the difference */
        c4 = rm_get()->cost;
        w_init();
        scene_everything();
        ce = rm_get()->cost;
        snprintf(d, sizeof d, "a new project %.1f%% of a block on the Move; a reverb +%.1f; a filter +%.1f; the reverb switched off %.1f; a pad made a drum synth +%.1f. The scene with everything in it: %.1f%% (its 99th percentile measured on the Move: 50.2%%)",
                 c0 / 10.0, (c1 - c0) / 10.0, (c2 - c1) / 10.0, (c3 - c2) / 10.0, (c4 - c3) / 10.0, ce / 10.0);
        ok("a project is reckoned from the devices it has switched on", c0 > 30 && c1 - c0 == 20 && c2 - c1 == 5 && c3 - c2 == -20 && c4 - c3 == 3 && ce > c0 && ce < 700, d);
    }

    /* ---- a host with a budget refuses what would pass it; one without takes everything */
    {
        char *before, *after;
        size_t n0, n1;
        int t, s, taken = 0, refused = 0, first = -1, cost, r1, r2, r3;
        uint32_t rev;
        w_init();
        w_new();
        rm_budget(FD_BUDGET_MOVE);
        for (t = 0; t < FD_NT && first < 0; t++)
            for (s = 0; s < 4 && first < 0; s++) {
                if (C(FC_INSERT_ADD, t, -1, -1, IN_REVERB, 0, 0) == -1000)
                    first = t * 4 + s;
                else
                    taken++;
            }
        cost = rm_get()->cost;
        snprintf(d, sizeof d, "%d reverbs were taken, one after another; the next was refused: %s. The project stands at %.1f%% of the budget's 70.0%%", taken, g_why, cost / 10.0);
        ok("past the budget a device is refused, in words", first >= 0 && taken >= 16 && taken < 32 && cost <= 700 && cost > 700 - 20 && strstr(g_why, "take a device out first"), d);
        before = st_to_text(&P, &n0), rev = fd_rev();
        for (t = 0; t < FD_NT; t++)
            refused += C(FC_INSERT_ADD, t, -1, -1, IN_REVERB, 0, 0) == -1000;
        r1 = C(FC_INSERT_ADD, 7, -1, -1, IN_GATE, 0, 0);            /* a light one still fits, or is refused too: either way by the same sum */
        after = st_to_text(&P, &n1);
        snprintf(d, sizeof d, "eight more reverbs asked for, eight refused (%d); the project's file is %s and its revision %s", refused, r1 == -1000 && n0 == n1 && !memcmp(before, after, n0) ? "the same bytes" : "changed only by what fitted",
                 r1 == -1000 && fd_rev() == rev ? "the same" : "moved only by what fitted");
        ok("a refused device changes nothing", refused == 8 && (r1 != -1000 || (n0 == n1 && !memcmp(before, after, n0) && fd_rev() == rev)), d);
        free(before), free(after);
        C(FC_INSERT_SET, 0, -1, 0, IN_NONE, 0, 0);      /* one taken out: there is room for one again */
        r2 = C(FC_INSERT_ADD, 0, -1, -1, IN_REVERB, 0, 0);
        C(FC_DEVICE_POWER, 0, -1, 2, 0, 0, 0);          /* an effect switched off costs nothing, so another fits; switching the first on again is then refused */
        r3 = C(FC_INSERT_ADD, 7, -1, -1, IN_FILTER, 0, 0);
        C(FC_INSERT_ADD, 7, -1, -1, IN_REVERB, 0, 0);
        snprintf(d, sizeof d, "one taken out, a reverb fits again (%s); an effect switched off makes room (%s), and switching it on again when the room is taken: %s", r2 != -1000 ? "yes" : "NO", r3 != -1000 ? "yes" : "NO",
                 C(FC_DEVICE_POWER, 0, -1, 2, 1, 0, 0) == -1000 ? g_why : "taken");
        ok("room is made by taking a device out or switching it off", r2 != -1000 && r3 != -1000 && rm_get()->cost <= 700, d);
        w_init();
        w_new();
        rm_budget(0);
        for (taken = 0, t = 0; t < FD_NT; t++)
            for (s = 0; s < 4; s++)
                taken += C(FC_INSERT_ADD, t, -1, -1, IN_REVERB, 0, 0) != -1000;
        {
            const float *res = w_res();
            snprintf(d, sizeof d, "with no budget set all %d reverbs are taken; the project is reckoned at %.1f%%, which a page is told beside a budget of %g", taken, res[10] / 10.0, (double)res[11]);
            ok("a host with no budget takes everything, and still says what the project is reckoned at", taken == 32 && res[10] > 700 && res[11] == 0, d);
        }
    }

    /* ---- a project made where there was more room, opened where there is a budget */
    {
        char *text;
        size_t n;
        int t, s, on = 0, there = 0, res;
        fd_reply r;
        w_init();
        w_new();
        rm_budget(0);
        for (t = 0; t < FD_NT; t++)
            for (s = 0; s < 4; s++)
                C(FC_INSERT_ADD, t, -1, -1, IN_REVERB, 0, 0);
        text = st_to_text(&P, &n);                      /* thirty-two reverbs: 79.4% */
        w_init();
        w_new();
        rm_budget(FD_BUDGET_MOVE);
        {
            const fd_cmd k = { FC_PROJECT_LOAD, 0, 0, -1, -1, -1, -1, 0, 0, 0, 0 };
            res = fd_cmd_apply(&k, text, (int)n, &r) ? r.result : -1000;
        }
        for (t = 0; t < FD_NT; t++)
            for (s = 0; s < 4; s++)
                there += P.t[t].ins[s] == IN_REVERB, on += P.t[t].ins[s] == IN_REVERB && !(P.t[t].off & (OFF_INS << s));
        snprintf(d, sizeof d, "opened with result %d (16: effects were switched off); all %d reverbs are still in it, %d switched on; it is reckoned at %.1f%% of the budget's 70.0%%; the first tracks keep theirs: %s",
                 res, there, on, rm_get()->cost / 10.0, !(P.t[0].off & (OFF_INS * 15)) ? "yes" : "NO");
        ok("a project past the budget opens whole, with its last effects switched off until it fits", res != -1000 && (res & 16) && there == 32 && on < 32 && on >= 20 && rm_get()->cost <= 700 && rm_get()->cost > 680
           && !(P.t[0].off & (OFF_INS * 15)), d);
        free(text);
    }

    printf(failed ? "%d FAILED\n" : "all passed\n", failed);
    return failed != 0;
}
