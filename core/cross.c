/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* The crossing: see cross.h. */
#include <pthread.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#include "cross.h"
#include "view.h"

#define NQ 128u
static fd_job *g_q[NQ];
static volatile uint32_t g_head, g_tail;                /* head: where the next job goes; tail: the next the audio thread does */
static pthread_mutex_t g_post = PTHREAD_MUTEX_INITIALIZER;     /* between the threads that ask. The audio thread never takes it */
static volatile unsigned g_worst;

int fd_post(fd_job *j)
{
    uint32_t h, n;
    int took = 0;
    __atomic_store_n(&j->done, 0, __ATOMIC_RELEASE);
    j->begun = 0;
    pthread_mutex_lock(&g_post);
    h = g_head, n = (h + 1) % NQ;
    if (n != __atomic_load_n(&g_tail, __ATOMIC_ACQUIRE)) {
        g_q[h] = j;
        __atomic_store_n(&g_head, n, __ATOMIC_RELEASE);
        took = 1;
    }
    pthread_mutex_unlock(&g_post);
    return took;
}

int fd_wait(const fd_job *j, int ms)
{
    const struct timespec nap = { 0, 250000 };          /* a quarter of a millisecond: a block is 2.9 */
    long left = (long)ms * 4;
    while (!__atomic_load_n(&j->done, __ATOMIC_ACQUIRE)) {
        if (left-- <= 0)
            return 0;
        nanosleep(&nap, 0);
    }
    return 1;
}

unsigned fd_cross_worst(void) { return __atomic_exchange_n(&g_worst, 0, __ATOMIC_RELAXED); }

/* ------------------------------------------------------------------ on the audio thread */
static void range(fd_job *j, size_t off, size_t len)
{
    if (len && j->nrng && j->rng[j->nrng - 1].off + j->rng[j->nrng - 1].len == off)     /* (one piece with the one before it: 515) */
        j->rng[j->nrng - 1].len += (uint32_t)len;
    else if (j->nrng < FD_NRNG && len)
        j->rng[j->nrng].off = (uint32_t)off, j->rng[j->nrng].len = (uint32_t)len, j->nrng++;
}
/* what a copy is to take: the pieces the engine marked as changed, each whole */
static void sync_begin(fd_job *j)
{
    const size_t head = offsetof(fd_project, t), upto = offsetof(fd_track, clip), tail = offsetof(fd_track, na);
    int t, c;
    fd_dirty_take(&j->dirty);
    j->rev = fd_rev();
    j->epoch = fd_epoch();
    j->nrng = 0, j->at = 0, j->begun = 1;
    if (j->full)
        j->dirty.all = 1;
    j->any = j->dirty.all || j->dirty.project || j->dirty.track || j->dirty.arr || j->dirty.sown[0] || j->dirty.sown[1] || j->dirty.sown[2];
    for (t = 0; t < FD_NT; t++)
        j->any |= FD_DIRTY_ANY(j->dirty, t) != 0;
    if (j->dirty.all) {
        range(j, 0, sizeof(fd_project));
        return;
    }
    if (j->dirty.project) {                             /* the head, but the strips' own clips and timelines: those come by their own marks (515) */
        const size_t s1 = offsetof(fd_project, ssel);
        range(j, 0, offsetof(fd_project, sclip));
        for (t = 0; t < 3; t++)
            range(j, offsetof(fd_project, sclip) + (size_t)t * sizeof P.sclip[0], FD_NC * sizeof(fd_clip));
        range(j, s1, offsetof(fd_project, stl) - s1);
        range(j, offsetof(fd_project, stl) + sizeof P.stl, head - offsetof(fd_project, stl) - sizeof P.stl);
    }
    for (t = 0; t < 3; t++) {
        if (j->dirty.arr & (1u << (FD_NT + t)))
            range(j, offsetof(fd_project, stl) + (size_t)t * sizeof(fd_tline), sizeof(fd_tline));
        for (c = FD_NC; c < FD_NCA; c++)
            if (j->dirty.sown[t] >> (c - FD_NC) & 1u)
                range(j, offsetof(fd_project, sclip) + (size_t)t * sizeof P.sclip[0] + (size_t)c * sizeof(fd_clip), sizeof(fd_clip));
    }
    for (t = 0; t < FD_NT; t++) {
        const size_t at = head + (size_t)t * sizeof(fd_track);
        if (j->dirty.track & (1u << t))                 /* a track without its clips: what lies before them */
            range(j, at, upto);
        if ((j->dirty.track | j->dirty.arr) & (1u << t))        /* .. and after: its arrangement, its devices' ids */
            range(j, at + tail, sizeof(fd_track) - tail);
        for (c = 0; c < FD_NCA; c++)
            if (FD_DIRTY_HAS(j->dirty, t, c))
                range(j, at + upto + (size_t)c * sizeof(fd_clip), sizeof(fd_clip));
    }
}
/* copies as much as the block's allowance has left. 1: all of it is across */
static int sync_step(fd_job *j, uint32_t *left)
{
    if (!j->begun)
        sync_begin(j);
    while (j->at < j->nrng) {
        const uint32_t n = j->rng[j->at].len < *left ? j->rng[j->at].len : *left;
        if (!n)
            return 0;
        memcpy((char *)j->into + j->rng[j->at].off, (const char *)&P + j->rng[j->at].off, n);
        j->rng[j->at].off += n, j->rng[j->at].len -= n, *left -= n;
        if (!j->rng[j->at].len)
            j->at++;
    }
    return 1;
}

static int g_hold;
void fd_cross_hold(int by) { g_hold += by; }
static int g_pics, g_pics_age;                          /* jobs whose pictures their asker is working out; for how many blocks there have been any */
int fd_cross_pics(void) { return __atomic_load_n(&g_pics, __ATOMIC_ACQUIRE); }
void fd_cross_pics_done(fd_job *j)
{
    if (!j->held)
        return;
    j->held = 0;
    if (__atomic_sub_fetch(&g_pics, 1, __ATOMIC_ACQ_REL) < 0)       /* (it had been given up on, below) */
        __atomic_store_n(&g_pics, 0, __ATOMIC_RELEASE);
}

/* A page's command is for the project that page was looking at. Between another project's opening (on the Move, or by another page) and that page's hearing
 * of it there is a moment: what it sends then would change the project that is open now. So it is refused, by the epoch, where the two meet: here (605). A
 * page that opened or made the project itself goes on in it at once. What has the same meaning in any project is done whatever is open: notes and the clock */
#define XPAGES 16
static uint32_t g_own[XPAGES + 1];                      /* the epoch each page made last */
static int other_project(const fd_job *j)
{
    const uint32_t now = fd_epoch();
    if (!j->seen || j->seen == now || g_own[j->from] == now)
        return 0;
    switch (j->cmd.op) {
    case FC_NOP: case FC_PLAY: case FC_STOP_ALL: case FC_MIDI_IN: case FC_PAD: case FC_FILL: case FC_METRONOME: case FC_PREVIEW:
        return 0;
    default:
        return 1;
    }
}
static void command(fd_job *j)
{
    const uint32_t was = fd_epoch();
    const int page = j->from >= 1 && j->from <= XPAGES;
    if (page && other_project(j)) {
        memset(&j->reply, 0, sizeof j->reply);
        j->ok = 0, j->reply.seq = j->cmd.seq, j->reply.rev = fd_rev(), j->reply.result = -1, j->reply.code = FD_E_OTHER_PROJECT;
        snprintf(j->reply.err, sizeof j->reply.err, "Another project was opened. Nothing was changed in it");
        return;
    }
    j->ok = fd_cmd_apply2(&j->cmd, j->blob, j->nblob, &j->prep, &j->reply);
    if (page && fd_epoch() != was)
        g_own[j->from] = fd_epoch();
}
void fd_cross_made(int from) { if (from >= 1 && from <= XPAGES) g_own[from] = fd_epoch(); }
void fd_cross_page_new(int from) { if (from >= 1 && from <= XPAGES) __atomic_store_n(&g_own[from], 0, __ATOMIC_RELEASE); }

void fd_cross_run(void)
{
    uint32_t left = XB_BYTES;
    int cmds = 0, tele = 0, peaks = 0;
    struct timespec a, b;
    unsigned us;
    /* An asker that never says its pictures are done (it stopped, or lost its way) must not keep commands waiting
     * for ever: after a third of a second they are applied again */
    if (!fd_cross_pics())
        g_pics_age = 0;
    else if (++g_pics_age > 128)
        __atomic_store_n(&g_pics, 0, __ATOMIC_RELEASE), g_pics_age = 0;
    if (g_tail == __atomic_load_n(&g_head, __ATOMIC_ACQUIRE))
        return;
    clock_gettime(CLOCK_MONOTONIC, &a);
    while (g_tail != __atomic_load_n(&g_head, __ATOMIC_ACQUIRE)) {
        fd_job *j = g_q[g_tail];
        if (j->kind == XJ_CMD) {
            if (g_hold || fd_cross_pics() || cmds++ >= XB_CMDS)     /* (held: the Move's controls are preparing a command of their own, core/app.c fd_ctl_cmd; or a page's pictures are being worked out) */
                break;
            command(j);
        } else if (j->kind == XJ_TELE) {
            if (tele++ >= XB_TELE)
                break;
            j->n = w_tele(j->t, j->c, j->wa, j->wb, j->load, j->out, j->cap);
            memcpy(j->rtl, w_rtl(), sizeof j->rtl);
            /* the effects' pictures: not here. A transform of 16384 points took this thread a millisecond on a desk
             * computer, a third of a block, for each one asked for (docs/M0-AUDIT.md 159). The asker works them out */
            if (j->n > 0 && j->nfx > 0 && !g_hold && x_plan_current())      /* (not in a block where a device may be about to be given back: the next) */
                j->held = 1, __atomic_add_fetch(&g_pics, 1, __ATOMIC_ACQ_REL);
            else if (j->n > 0)                          /* (none asked for, or none handed over just now: the count alone, and the page's panels stand as they were) */
                j->n += w_tele_fx(j->fxt >= FD_PT_STRIP(0) ? j->fxt : j->t, 0, j->fxs, j->fxn, j->out + j->n, j->cap - j->n);      /* (a strip chosen: its locked values even with no picture asked for, review 9) */
        } else if (j->kind == XJ_PEAKS) {
            if (peaks++ >= 1)
                break;
            j->n = w_peaks_part(j->t, j->c, j->wa, j->cap, j->out);
        } else if (!sync_step(j, &left))
            break;                                      /* the rest of the copy next block; what is behind it waits */
        __atomic_store_n(&j->done, 1, __ATOMIC_RELEASE);
        __atomic_store_n(&g_tail, (g_tail + 1) % NQ, __ATOMIC_RELEASE);
    }
    clock_gettime(CLOCK_MONOTONIC, &b);
    us = (unsigned)((b.tv_sec - a.tv_sec) * 1000000L + (b.tv_nsec - a.tv_nsec) / 1000L);
    if (us > g_worst)
        g_worst = us;
}
