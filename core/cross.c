/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* The crossing: see cross.h. */
#include <pthread.h>
#include <stddef.h>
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
    if (j->nrng < FD_NRNG && len)
        j->rng[j->nrng].off = (uint32_t)off, j->rng[j->nrng].len = (uint32_t)len, j->nrng++;
}
/* what a copy is to take: the pieces the engine marked as changed, each whole */
static void sync_begin(fd_job *j)
{
    const size_t head = offsetof(fd_project, t), upto = offsetof(fd_track, clip), tail = offsetof(fd_track, na);
    int t, c;
    fd_dirty_take(&j->dirty);
    j->rev = fd_rev();
    j->nrng = 0, j->at = 0, j->begun = 1;
    if (j->full)
        j->dirty.all = 1;
    j->any = j->dirty.all || j->dirty.project || j->dirty.track || j->dirty.arr;
    for (t = 0; t < FD_NT; t++)
        j->any |= j->dirty.clip[t] != 0;
    if (j->dirty.all) {
        range(j, 0, sizeof(fd_project));
        return;
    }
    if (j->dirty.project)
        range(j, 0, head);
    for (t = 0; t < FD_NT; t++) {
        const size_t at = head + (size_t)t * sizeof(fd_track);
        if (j->dirty.track & (1u << t))                 /* a track without its clips: what lies before them */
            range(j, at, upto);
        if ((j->dirty.track | j->dirty.arr) & (1u << t))        /* .. and after: its arrangement, its devices' ids */
            range(j, at + tail, sizeof(fd_track) - tail);
        for (c = 0; c < FD_NC; c++)
            if (j->dirty.clip[t] & (1u << c))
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

void fd_cross_run(void)
{
    uint32_t left = XB_BYTES;
    int cmds = 0, tele = 0;
    struct timespec a, b;
    unsigned us;
    if (g_tail == __atomic_load_n(&g_head, __ATOMIC_ACQUIRE))
        return;
    clock_gettime(CLOCK_MONOTONIC, &a);
    while (g_tail != __atomic_load_n(&g_head, __ATOMIC_ACQUIRE)) {
        fd_job *j = g_q[g_tail];
        if (j->kind == XJ_CMD) {
            if (cmds++ >= XB_CMDS)
                break;
            j->ok = fd_cmd_apply2(&j->cmd, j->blob, j->nblob, &j->prep, &j->reply);
        } else if (j->kind == XJ_TELE) {
            if (tele++ >= XB_TELE)
                break;
            j->n = w_tele(j->t, j->c, j->wa, j->wb, j->load, j->out, j->cap);
            if (j->n > 0)
                j->n += w_tele_fx(j->t, j->nfx, j->fxs, j->fxn, j->out + j->n, j->cap - j->n);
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
