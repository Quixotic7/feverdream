/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* Memory for devices' states, made ready off the thread that makes the sound (docs/M0-AUDIT.md 22, 23).
 *
 * A pool is a size of block. Threads that may take the time (pool_provide: a host's server thread, the Move's control
 * thread, or the one thread where there is only one) keep each pool holding one ready block, and as many more as the
 * thread that makes the sound has asked for and not got. That thread takes a block with one atomic swap, takes no
 * memory itself, and frees none: what it lets go is put by (d_trash). A block is all zeros when it is handed over,
 * and every page of it has been touched. */
#include <stdlib.h>
#include <string.h>

#include "core.h"

#define NPOOL 32                /* sizes of block: each instrument and effect of the engine's own with a state of its own size, and room for those from outside */
#define NSPARE 4
static struct { size_t size; void *spare[NSPARE]; int want; } PO[NPOOL];
static int g_npool;

/* the pool of that size, made the first time it is asked for: called while things are set up, before any sound */
int pool_of(size_t size)
{
    int i;
    for (i = 0; i < g_npool; i++)
        if (PO[i].size == size)
            return i;
    if (g_npool >= NPOOL)
        return -1;
    PO[g_npool].size = size;
    return g_npool++;
}
void *pool_take(int p)
{
    int i;
    if (p < 0 || p >= g_npool)
        return 0;
    for (i = 0; i < NSPARE; i++) {
        void *b = __atomic_exchange_n(&PO[p].spare[i], 0, __ATOMIC_ACQ_REL);
        if (b)
            return b;
    }
    PO[p].want++;                                       /* none ready: asked for, and tried again at the next stretch */
    return 0;
}
void pool_wants_clear(void)
{
    int i;
    for (i = 0; i < g_npool; i++)
        PO[i].want = 0;
}
void pool_provide(void)
{
    int p, i;
    for (p = 0; p < g_npool; p++) {
        int have = 0, need = 1 + __atomic_load_n(&PO[p].want, __ATOMIC_RELAXED);
        for (i = 0; i < NSPARE; i++)
            have += __atomic_load_n(&PO[p].spare[i], __ATOMIC_RELAXED) != 0;
        for (i = 0; i < NSPARE && have < need; i++) {
            void *expect = 0, *b;
            if (__atomic_load_n(&PO[p].spare[i], __ATOMIC_RELAXED))
                continue;
            if (!(b = malloc(PO[p].size)))
                return;
            memset(b, 0, PO[p].size);
            if (__atomic_compare_exchange_n(&PO[p].spare[i], &expect, b, 0, __ATOMIC_ACQ_REL, __ATOMIC_RELAXED))
                have++;
            else
                free(b);
        }
    }
}
