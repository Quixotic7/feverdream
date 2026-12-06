/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* What the engine costs (docs/M0-AUDIT.md 32): measured, and reckoned.
 *
 * Measured. The host that makes the sound says how long each block took (rm_block). The times are counted into bins
 * over a window of about ten seconds; at the window's end the middle one, the ninety-ninth of a hundred and the
 * longest are worked out and kept until the next window is done. The design's gate is the ninety-ninth under 70% of a
 * block. Also kept: the most voices that sounded, the sound memory held, and the notes that were dropped.
 *
 * Reckoned. Each kind of device has a cost class in the registry, from the benchmark run on the Move. A project's
 * cost is the classes of the devices it has switched on, added up, in tenths of a percent of a block on the Move. A
 * host may set a budget: past it, a command that would add a device is refused, in words (core/cmd.c). A host that
 * sets none adds freely and is only told how the project stands against the Move's budget.
 *
 * Everything here runs on the thread that makes the sound and takes no memory. Another thread reads the kept
 * figures as they are: each is one number, and a reading taken mid-change is off by a window at worst. */
#include <string.h>

#include "core.h"

#define NBIN 160                /* a block's time in bins of 1.25% of a block, to twice a block */
#define WINDOW 3445             /* blocks in a window: ten seconds */

static fd_res R;
static uint16_t g_bin[NBIN];
static uint32_t g_n;
static double g_sum;
static float g_worst;
static int g_vpk, g_budget, g_stale = 1;

void rm_dirty(void) { g_stale = 1; }
const fd_res *rm_peek(void) { return &R; }                /* the figures as they stand, for a thread that must not look at the project */
const fd_res *rm_get(void)
{
    if (g_stale)                                        /* reckoned again only after the project changed */
        g_stale = 0, R.cost = rm_cost(&P), R.mem_mb = (float)d_sample_bytes() / 1048576.0f, R.dropped = Q.dropped;
    return &R;
}
void rm_budget(int tenths) { g_budget = tenths < 0 ? 0 : tenths; R.budget = g_budget; }

/* what one device of each class costs, in tenths of a percent of a block on the Move: none, light, medium, heavy.
 * The classes' edges are the benchmark's (tools/bench.c): light under 0.5% of a block, medium under 2%. Each class is
 * reckoned at its upper edge, and a heavy one at 4%, so the reckoning errs on the dear side: on the Move the dearest
 * light device measured 0.46% of a block and the dearest medium one 1.31%, and a block's 99th percentile ran about
 * one and a half times its middle. A kit's pad is reckoned at a quarter of its class: it costs only while it sounds
 * (0.10% measured for a sampled pad, 0.57% for a drum synth, each struck every time). */
static const int CLASS[4] = { 0, 5, 20, 40 };
#define BASE 30                 /* the clock, eight sequencers, the mix and the way out, with nothing loaded: 3% */

int rm_cost(const fd_project *p)
{
    fd_inst in[FD_NINST];
    int t, i, n, sum = BASE;
    for (t = -1; t < FD_NT; t++) {
        n = r_list((fd_project *)p, t, in, FD_NINST);
        for (i = 0; i < n; i++)
            if (in[i].on && in[i].ty && in[i].role != RL_SEQ && in[i].role != RL_MIX && in[i].role != RL_STRIP)
                sum += in[i].role == RL_PAD || in[i].role == RL_LAY ? (CLASS[in[i].ty->cost & 3] + 3) / 4 : CLASS[in[i].ty->cost & 3];
    }
    return sum;
}
/* would the project, changed as the caller means to change it, be past the host's budget? 0 where no budget is set */
int rm_over(const fd_project *p) { return g_budget > 0 && rm_cost(p) > g_budget; }

/* the host, after each block: how long it took to make, and how long a block lasts, both in microseconds */
void rm_block(unsigned us, unsigned block_us)
{
    const float share = block_us ? (float)us / (float)block_us : 0;
    int b = (int)(share * 80.0f), v = d_voices();
    b = b < 0 ? 0 : b >= NBIN ? NBIN - 1 : b;
    g_bin[b]++, g_n++, g_sum += share;
    if (share > g_worst) g_worst = share;
    if (v > g_vpk) g_vpk = v;
    R.blocks++;
    if (share > 0.7f) R.over70++;
    if (share > 1.0f) R.over100++;
    if (share > R.worst_ever) R.worst_ever = share;
    if (g_n >= WINDOW) {
        uint32_t at = 0;
        int k, got50 = 0;
        for (k = 0; k < NBIN; k++) {                    /* the bin the middle block lies in, and the bin the ninety-ninth of a hundred lies in: each is said at its upper edge */
            at += g_bin[k];
            if (!got50 && at * 2 >= g_n)
                R.p50 = (float)(k + 1) / 80.0f, got50 = 1;
            if (at * 100 >= g_n * 99) {
                R.p99 = (float)(k + 1) / 80.0f;
                break;
            }
        }
        R.load = (float)(g_sum / g_n), R.worst = g_worst, R.voices_peak = g_vpk;
        g_stale = 1;                                    /* the memory held and the notes dropped are looked at again */
        R.windows++;
        memset(g_bin, 0, sizeof g_bin);
        g_n = 0, g_sum = 0, g_worst = 0, g_vpk = 0;
    }
}
/* an engine begun again in one process: the figures begin again too */
void rm_reset(void)
{
    const int b = g_budget;
    memset(&R, 0, sizeof R), memset(g_bin, 0, sizeof g_bin);
    g_n = 0, g_sum = 0, g_worst = 0, g_vpk = 0;
    R.budget = b, g_stale = 1;
}
/* what a device of a kind would add, in the same tenths: for a command that is about to add one */
int rm_class_cost(int cls, int pad) { return pad ? (CLASS[cls & 3] + 3) / 4 : CLASS[cls & 3]; }

/* A project that came whole from somewhere else (opened, or a kit put on a track) may be past this host's budget.
 * Nothing of it is thrown away: its effects are switched off, the last track's last effect first, until it fits.
 * They stay in the project with their values and can be switched on again when there is room. Returns how many were
 * switched off; 0 where no budget is set or it fits */
int rm_park(fd_project *p)
{
    int t, s, n = 0;
    if (g_budget <= 0)
        return 0;
    for (t = FD_NT - 1; t >= 0 && rm_cost(p) > g_budget; t--)
        for (s = FD_NINS - 1; s >= 0 && rm_cost(p) > g_budget; s--)
            if (p->t[t].ins[s] != IN_NONE && !(p->t[t].off & (OFF_INS << s)))
                p->t[t].off |= (uint8_t)(OFF_INS << s), n++;
    g_stale = 1;
    return n;
}
