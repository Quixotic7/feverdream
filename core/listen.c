/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* Listening (docs/M0-AUDIT.md 59): the host's whole output, as it goes to its own way out, handed to pages that ask to
 * hear it. The design is RemoteFM1 for Move's (its listen.c): the thread that makes the sound copies each finished
 * block into a ring that only it writes and only the server's thread reads, whole blocks or none; and, while a
 * listener wants the host itself quiet, lets the block down to nothing for the host over a few milliseconds, and up
 * again after. With no listener the tap costs the reading of one number.
 *
 * THREADS: fd_listen_tap is the audio thread's alone; fd_listen_set and fd_listen_read are the server thread's alone;
 * fd_listen_stats may be read from anywhere. No lock: two counters, each written by one side. */
#include <string.h>

#include "core.h"

#define LR 16384                /* frames the ring holds: 371 ms */
#define RAMP 256                /* frames the host's own sound takes to go or come back: 5.8 ms */

static int16_t g_ring[LR * 2];
static volatile uint32_t g_w, g_r;      /* frames ever written, frames ever read */
static volatile int g_on, g_mute;
static volatile int g_keep = 1;         /* the host keeps its own sound, whatever page listens: at every launch, and when the player asks for it (settings, SOUND OUT). Until LISTEN is clicked in a page (docs/M0-AUDIT.md 213) */
static volatile uint32_t g_tapped, g_dropped;
static int32_t g_gain = 32768;          /* the audio thread's: what of the block the host itself plays, of 32768 */

void fd_listen_tap(int16_t *out, int frames)
{
    const int on = __atomic_load_n(&g_on, __ATOMIC_ACQUIRE);
    const int32_t target = on && __atomic_load_n(&g_mute, __ATOMIC_ACQUIRE) && !__atomic_load_n(&g_keep, __ATOMIC_ACQUIRE) ? 0 : 32768;
    int i;
    if (frames <= 0)
        return;
    if (on) {
        const uint32_t w = g_w, r = __atomic_load_n(&g_r, __ATOMIC_ACQUIRE);
        if (LR - (w - r) >= (uint32_t)frames) {
            const uint32_t at = w & (LR - 1), first = LR - at < (uint32_t)frames ? LR - at : (uint32_t)frames;
            memcpy(g_ring + at * 2, out, first * 4);
            memcpy(g_ring, out + first * 2, ((uint32_t)frames - first) * 4);
            __atomic_store_n(&g_w, w + (uint32_t)frames, __ATOMIC_RELEASE);
            __atomic_store_n(&g_tapped, g_tapped + 1, __ATOMIC_RELAXED);
        } else
            __atomic_store_n(&g_dropped, g_dropped + 1, __ATOMIC_RELAXED);     /* the reader is behind: this block is not heard there */
    }
    if (g_gain != target) {                             /* on its way down or up */
        for (i = 0; i < frames; i++) {
            g_gain += g_gain < target ? 32768 / RAMP : -(32768 / RAMP);
            g_gain = g_gain < 0 ? 0 : g_gain > 32768 ? 32768 : g_gain;
            out[2 * i] = (int16_t)((out[2 * i] * g_gain) >> 15);
            out[2 * i + 1] = (int16_t)((out[2 * i + 1] * g_gain) >> 15);
        }
    } else if (!target)
        memset(out, 0, (size_t)frames * 4);
}

void fd_listen_set(int listeners, int mute)
{
    const int was = __atomic_load_n(&g_on, __ATOMIC_RELAXED);
    if (listeners > 0 && !was)                          /* the first listener: nothing old is heard (nothing is being written now) */
        __atomic_store_n(&g_r, __atomic_load_n(&g_w, __ATOMIC_ACQUIRE), __ATOMIC_RELEASE);
    __atomic_store_n(&g_mute, listeners > 0 && mute, __ATOMIC_RELEASE);
    __atomic_store_n(&g_on, listeners > 0, __ATOMIC_RELEASE);
}
static volatile int g_drops;              /* times the player took the sound back from the pages (settings, SOUND OUT): each stops them listening */
void fd_listen_drop(void) { __atomic_add_fetch(&g_drops, 1, __ATOMIC_RELEASE); }
int fd_listen_drops(void) { return __atomic_load_n(&g_drops, __ATOMIC_ACQUIRE); }
void fd_listen_click(void) { __atomic_store_n(&g_keep, 0, __ATOMIC_RELEASE); }     /* LISTEN was clicked in a page: only that lets a page quiet the host */

int fd_listen_read(int16_t *dst, int frames)
{
    const uint32_t r = g_r, w = __atomic_load_n(&g_w, __ATOMIC_ACQUIRE), at = r & (LR - 1);
    uint32_t first;
    if (frames <= 0 || frames > LR || w - r < (uint32_t)frames)
        return 0;
    first = LR - at < (uint32_t)frames ? LR - at : (uint32_t)frames;
    memcpy(dst, g_ring + at * 2, first * 4);
    memcpy(dst + first * 2, g_ring, ((uint32_t)frames - first) * 4);
    __atomic_store_n(&g_r, r + (uint32_t)frames, __ATOMIC_RELEASE);
    return 1;
}

/* What keeps the host's own sound quiet now (the settings' SOUND OUT row): 0 nothing; 1 its test mode, at fd_host_test_vol
 * percent; 2 a page that listens and wants it quiet. The test mode is the host's (plat/move): it gives the two hooks */
int (*fd_host_test_vol)(void);
void (*fd_host_test_off)(void);
int fd_sound_held(void)
{
    if (fd_host_test_vol && fd_host_test_vol() < 100)
        return 1;
    return __atomic_load_n(&g_on, __ATOMIC_ACQUIRE) && __atomic_load_n(&g_mute, __ATOMIC_ACQUIRE) && !__atomic_load_n(&g_keep, __ATOMIC_ACQUIRE) ? 2 : 0;
}
void fd_sound_free(void)                                /* both let go: the test mode off, and no page keeps the host quiet */
{
    if (fd_host_test_off && fd_host_test_vol && fd_host_test_vol() < 100)
        fd_host_test_off();
    __atomic_store_n(&g_keep, 1, __ATOMIC_RELEASE);
}

void fd_listen_stats(uint32_t *tapped, uint32_t *dropped, int *on, int *mute)
{
    *tapped = __atomic_load_n(&g_tapped, __ATOMIC_RELAXED), *dropped = __atomic_load_n(&g_dropped, __ATOMIC_RELAXED);
    *on = __atomic_load_n(&g_on, __ATOMIC_RELAXED), *mute = __atomic_load_n(&g_mute, __ATOMIC_RELAXED) && !__atomic_load_n(&g_keep, __ATOMIC_RELAXED);
}
