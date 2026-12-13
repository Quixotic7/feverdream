/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* A page's FM-1, carried across (fm1pipe.h). Two byte rings under one lock; nothing here waits. */
#include "fm1pipe.h"

#include <pthread.h>
#include <string.h>
#include <time.h>

#define IN_CAP (16 * 1024)              /* from the FM-1: its answers and its panel, a few hundred bytes a second */
#define OUT_CAP (64 * 1024)             /* to it: the screen's tiles, at most two frames of 14 KB in flight */
#define QUIET_MS 6000u                  /* an owner not heard from this long has gone */

static pthread_mutex_t g_mu = PTHREAD_MUTEX_INITIALIZER;
static struct {
    int owner;                          /* the client that owns the pipe, -1 none */
    uint32_t gen, heard;
    int transport;
    char name[32];
    uint8_t in[IN_CAP], out[OUT_CAP];
    int in_n, out_n;
    uint32_t refused;                   /* the FM-1's messages refused for want of room (fm1pipe_refused) */
} P = {.owner = -1};

static uint32_t ms(void)                /* its own clock: the two threads' own may not agree */
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint32_t)(t.tv_sec * 1000 + t.tv_nsec / 1000000);
}
static void free_pipe(void) { P.owner = -1, P.in_n = P.out_n = 0; }

void fm1pipe_page_in(int cl, const uint8_t *d, int n)
{
    const uint32_t now_ms = ms();
    pthread_mutex_lock(&g_mu);
    if (n < 0 || (n >= 1 && d[0] == 0)) {              /* gone, or no FM-1 there any more */
        if (cl == P.owner)
            free_pipe();
    } else if (n >= 2 && d[0] == 1) {                  /* an offer */
        if (P.owner >= 0 && cl != P.owner && now_ms - P.heard > QUIET_MS)
            free_pipe();
        if (P.owner < 0) {
            int k = n - 2 < (int)sizeof P.name - 1 ? n - 2 : (int)sizeof P.name - 1;
            P.owner = cl, P.in_n = P.out_n = 0, P.transport = d[1] ? FM1P_BLE : FM1P_USB;
            if (++P.gen == 0)
                P.gen = 1;
            for (int i = 0; i < k; i++)
                P.name[i] = d[2 + i] >= 32 && d[2 + i] < 127 ? (char)d[2 + i] : ' ';
            P.name[k] = 0;
        }
        if (cl == P.owner)
            P.heard = now_ms;
    } else if (n >= 1 && d[0] == 2 && cl == P.owner) { /* its bytes */
        const int k = n - 1;                           /* one whole message of the FM-1's (the page sends each alone) */
        if (k <= IN_CAP - P.in_n) {
            memcpy(P.in + P.in_n, d + 1, (size_t)k);
            P.in_n += k;
        } else
            P.refused++;                               /* never a part of one: the stream would break mid-message. (A link that stopped
                                                        * reading is dropped for its silence: fm1link.c, 6 s without PANEL_R) */
        P.heard = now_ms;
    }
    pthread_mutex_unlock(&g_mu);
}

int fm1pipe_page_out(int *cl, uint8_t *out, int cap)
{
    int k = 0;
    pthread_mutex_lock(&g_mu);
    if (P.owner >= 0 && P.out_n) {
        k = P.out_n < cap ? P.out_n : cap;
        memcpy(out, P.out, (size_t)k);
        memmove(P.out, P.out + k, (size_t)(P.out_n - k));
        P.out_n -= k, *cl = P.owner;
    }
    pthread_mutex_unlock(&g_mu);
    return k;
}

uint32_t fm1pipe_offered(char *name, int cap, int *transport)
{
    const uint32_t now_ms = ms();
    uint32_t g = 0;
    pthread_mutex_lock(&g_mu);
    if (P.owner >= 0 && now_ms - P.heard > QUIET_MS)
        free_pipe();
    if (P.owner >= 0) {
        g = P.gen;
        if (name && cap > 0) {
            strncpy(name, P.name, (size_t)cap - 1);
            name[cap - 1] = 0;
        }
        if (transport)
            *transport = P.transport;
    }
    pthread_mutex_unlock(&g_mu);
    return g;
}

int fm1pipe_read(uint32_t gen, uint8_t *buf, int cap)
{
    int k = -1;
    pthread_mutex_lock(&g_mu);
    if (P.owner >= 0 && P.gen == gen) {
        k = P.in_n < cap ? P.in_n : cap;
        memcpy(buf, P.in, (size_t)k);
        memmove(P.in, P.in + k, (size_t)(P.in_n - k));
        P.in_n -= k;
    }
    pthread_mutex_unlock(&g_mu);
    return k;
}

int fm1pipe_write(uint32_t gen, const uint8_t *p, int n)
{
    int k = -1;
    pthread_mutex_lock(&g_mu);
    if (P.owner >= 0 && P.gen == gen) {
        k = n < OUT_CAP - P.out_n ? n : OUT_CAP - P.out_n;
        memcpy(P.out + P.out_n, p, (size_t)k);
        P.out_n += k;
    }
    pthread_mutex_unlock(&g_mu);
    return k;
}

uint32_t fm1pipe_refused(void)
{
    pthread_mutex_lock(&g_mu);
    const uint32_t r = P.refused;
    pthread_mutex_unlock(&g_mu);
    return r;
}
