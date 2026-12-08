/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* The crossing (docs/M0-AUDIT.md 19): how a thread that does not make the sound asks the one that does.
 *
 * The audio thread owns the engine: the project, the sequencer, the voices. No other thread reads or changes them,
 * and the audio thread waits for no other thread. Another thread hands it a job, a small fixed piece of work, and
 * the audio thread does the jobs waiting, in the order they came, before it makes each block (fd_cross_run):
 *
 *   XJ_CMD    apply one command. Whatever of it takes time or memory was done already, by the thread that asked
 *             (fd_cmd_prepare): a project's text parsed, a sound's memory taken and filled
 *   XJ_SYNC   copy what changed in the project since the last such job into the asker's own copy, and say what it
 *             was. The asker turns its copy into text for clients, at its leisure
 *   XJ_TELE   fill a block of numbers with what moves: the clock, playheads, meters, scopes
 *
 * What the audio thread does for jobs in one block is bounded: XB_CMDS commands, XB_BYTES copied, XB_TELE blocks of
 * numbers. A long copy (the whole project) carries on over the next blocks, and the jobs behind it wait, so a copy
 * is always of one moment. Nothing here allocates, frees, locks or touches a file on the audio thread. */
#ifndef FD_CROSS_H
#define FD_CROSS_H

#include "cmd.h"
#include "core.h"

#define XB_CMDS 16
#define XB_BYTES (64u * 1024u)
#define XB_TELE 4
#define FD_NRNG 160             /* the most pieces one copy can be in: the project's own values, 8 tracks twice, 128 clips */

enum { XJ_CMD, XJ_SYNC, XJ_TELE };
#define FD_TELE_FX 6            /* the most effects' pictures one page is sent at a time */
typedef struct fd_job {
    int kind;
    volatile int done;          /* set by the audio thread when the job is finished: until then the job is its */
    /* XJ_CMD */
    fd_cmd cmd;
    const void *blob;           /* must stay where it is until done */
    int nblob, ok;
    fd_prep prep;
    fd_reply reply;
    /* XJ_SYNC */
    fd_project *into;           /* the asker's copy */
    int full;                   /* 1: copy everything, whatever changed */
    fd_dirty dirty;             /* what had changed */
    uint32_t rev;               /* the revision the copy stands at */
    int any;                    /* 0: nothing had changed, and nothing was copied */
    struct { uint32_t off, len; } rng[FD_NRNG];
    int nrng, at, begun;
    /* XJ_TELE */
    int t, c, cap, n;           /* which track and clip; how big out is; how much was written */
    float load;
    int wa, wb;                 /* .. and the stretch of the sample's outline wanted, each end 0..32767 of the sound; none (wb not past wa): the whole */
    int nfx, fxs[FD_TELE_FX], fxn[FD_TELE_FX];      /* the effects' pictures on the page's screen: each one's slot and size (core/fx.c x_fx_view) */
    uint8_t *out;
} fd_job;

int fd_post(fd_job *j);                 /* hand a job over. 0: too many are waiting already, and this one was not taken */
int fd_wait(const fd_job *j, int ms);   /* wait for it. 0: the audio thread did not come to it in that time */
void fd_cross_run(void);                /* the audio thread, before each block */
unsigned fd_cross_worst(void);          /* the longest fd_cross_run took, in microseconds, since this was last asked */

#endif
