/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* A headless engine on a desk, behind a socket (docs/M0-AUDIT.md 5.9): make host. It runs the same engine the page's
 * WebAssembly does and the same server the Move will (plat/net), with no sound card: the sound is made at its real
 * pace and thrown away. It is for building and checking the protocol without the unit. A page opened from it has
 * the engine HERE, in this process, not in the browser; closing the page stops nothing.
 *
 *   fd-host [--port N] [--www DIR] [--lan] [--seconds N]
 *
 *   --port N      where to listen (default 7740)
 *   --www DIR     the page's files (default web)
 *   --lan         listen to the local network, not only this machine. There is no password: anyone who can reach
 *                 the port can change the project
 *   --seconds N   stop after that long (for the checks) */
#define _GNU_SOURCE
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "core.h"
#include "cross.h"
#include "serve.h"

void w_init(void);
extern int (*w_load_hook)(int t, int slot, const char *ref);
float *w_render(int frames);

static pthread_mutex_t g_mu;                            /* made in main, as the Move's host makes its own: the same thread may take it again */
static pthread_t g_audio;                               /* the thread that makes the sound: here, the main one */
static volatile sig_atomic_t g_stop;
static volatile float g_load;
static volatile int g_faults;                           /* times the engine's lock was taken by a thread that is not the audio thread */
static volatile unsigned g_worst;                       /* the longest the audio thread spent on other threads' jobs before a block, in microseconds */

/* The engine's own lock (app_lock), a real one as on the Move. Here only the audio thread has any business taking
 * it: the server reaches the engine through the crossing alone (core/cross.h). Any other thread taking it is a
 * fault of the kind that froze the Move, counted here and shown at /engine, where the checks look. */
void app_lock(void)
{
    if (!pthread_equal(pthread_self(), g_audio))
        g_faults++;
    pthread_mutex_lock(&g_mu);
}
void app_unlock(void) { pthread_mutex_unlock(&g_mu); }
int fd_host_faults(void) { return g_faults; }
unsigned fd_host_worst(void) { return g_worst; }
static float load(void) { return g_load; }
static void on_signal(int s) { (void)s; g_stop = 1; }
/* for the checks: on SIGUSR1 the audio thread stops coming round for three seconds, as a stuck one would. The server
 * must go on answering meanwhile, and what was asked of the engine must be done when it comes back */
static volatile sig_atomic_t g_stall;
static void on_stall(int s) { (void)s; g_stall = 1; }

static double now(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec + (double)t.tv_nsec / 1e9;
}

static void say_line(const char *line) { fprintf(stderr, "%s\n", line); }
/* --projects: a pretend list of projects kept on this host, for the page's PROJECTS (plat/net/serve.c 9, 10). Nothing is
 * written: each ask is done to the list at once, so the page's side of it can be tried without a Move */
static char g_pn[8][48] = { "DEMO", "NIGHT_DRIVE" };
static int g_np = 2, g_po = 0, g_pseq, g_pok = 1, g_pwhat;
static char g_pmsg[64] = "";
static int desk_proj(int what, const char *name, char *out, int cap)
{
    int i, at;
    if (what == 0) {
        at = snprintf(out, (size_t)cap, "{\"open\":\"%s\",\"seq\":%d,\"ok\":%d,\"what\":%d,\"busy\":0,\"msg\":\"%s\",\"list\":[", g_pn[g_po], g_pseq, g_pok, g_pwhat, g_pmsg);
        for (i = 0; i < g_np; i++)
            at += snprintf(out + at, (size_t)(cap - at), "%s\"%s\"", i ? "," : "", g_pn[i]);
        return at + snprintf(out + at, (size_t)(cap - at), "]}");
    }
    g_pwhat = what, g_pok = 1, g_pseq++;
    for (i = 0; i < g_np && strcmp(g_pn[i], name); i++)
        ;
    if (what == 1 && i < g_np) g_po = i;                                    /* OPEN */
    else if ((what == 2 || what == 3) && g_np < 8) snprintf(g_pn[g_np], 48, "PROJECT_%d", g_np + 1), g_po = what == 2 ? g_np : g_po, g_np++;     /* NEW, COPY */
    else if (what == 4 && i < g_np && i != g_po) { memmove(g_pn[i], g_pn[i + 1], (size_t)(g_np - i - 1) * 48), g_np--, g_po -= g_po > i; }   /* FORGET */
    else if ((what == 7 || what == 8) && strspn(name, "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_- ") != strlen(name)) g_pok = 0;      /* (as the Move: not a name a project can have) */
    else if (what == 7 && g_np < 8) { snprintf(g_pn[g_np], 48, "%s", name), g_po = g_np++; }      /* SAVE AS */
    else if (what == 8) snprintf(g_pn[g_po], 48, "%s", name);              /* RENAME */
    else if (what != 5) g_pok = 0;
    for (i = 0; g_pn[g_po][i]; i++) if (g_pn[g_po][i] == ' ') g_pn[g_po][i] = '_';
    snprintf(g_pmsg, sizeof g_pmsg, "%s", g_pok ? g_pn[g_po] : "That could not be done");
    return 1;
}
int main(int argc, char **argv)
{
    static serve_host H = { "desk", load, 0, 0, 0, 0 };     /* (no leave: a desk host has no Move to go back to) */
    const char *www = "web", *addr = "127.0.0.1";
    const double block = 128.0 / FD_SR;
    double next, busy = 0, until = 0;
    int port = 7740, i, n = 0;
    pthread_mutexattr_t ma;
    pthread_mutexattr_init(&ma);
    pthread_mutexattr_settype(&ma, PTHREAD_MUTEX_RECURSIVE);
    pthread_mutex_init(&g_mu, &ma);
    g_audio = pthread_self();
    for (i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--port") && i + 1 < argc) port = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--projects")) H.proj = desk_proj;
        else if (!strcmp(argv[i], "--www") && i + 1 < argc) www = argv[++i];
        else if (!strcmp(argv[i], "--devices") && i + 1 < argc) fd_devices_load(argv[++i], say_line);     /* every library in that folder: devices from outside */
        else if (!strcmp(argv[i], "--data") && i + 1 < argc) so_set_dir(argv[++i]), w_load_hook = d_sample_load;     /* a project's folder: sounds sent up are stored in it, and read from it */
        else if (!strcmp(argv[i], "--lan")) addr = "0.0.0.0";
        else if (!strcmp(argv[i], "--seconds") && i + 1 < argc) until = atof(argv[++i]);
        else {
            fprintf(stderr, "usage: fd-host [--port N] [--www DIR] [--lan] [--seconds N]\n");
            return 2;
        }
    }
    signal(SIGINT, on_signal);
    signal(SIGTERM, on_signal);
    signal(SIGPIPE, SIG_IGN);
    signal(SIGUSR1, on_stall);
    w_init();
    if (!serve_start(&H, addr, port, www)) {
        fprintf(stderr, "fd-host: cannot listen on %s:%d\n", addr, port);
        return 1;
    }
    printf("fd-host: the engine is here, with no sound card. The page: http://%s:%d/\n", !strcmp(addr, "0.0.0.0") ? "localhost" : addr, port);
    fflush(stdout);
    next = now();
    if (until > 0)
        until += next;
    while (!g_stop && (until <= 0 || now() < until)) {  /* a block of sound every 2.9 ms, made and thrown away */
        const double t0 = now();
        if (g_stall) {
            const struct timespec three = { 3, 0 };
            g_stall = 0;
            nanosleep(&three, 0);
            next = now();
            continue;
        }
        if (t0 < next) {
            const double wait = next - t0;
            struct timespec ts = { (time_t)wait, (long)((wait - (double)(time_t)wait) * 1e9) };
            nanosleep(&ts, 0);
            continue;
        }
        app_lock();
        {
            const double a = now();
            unsigned us;
            fd_cross_run();                             /* what the server has asked for, before the block is made */
            us = fd_cross_worst();
            if (us > g_worst)
                g_worst = us;
            {   /* no sound card here, but a page can listen (docs/M0-AUDIT.md 59): the block as a host with one would play it */
                const float *f = w_render(128);
                int16_t pcm[256];
                int k;
                for (k = 0; k < 128; k++) {
                    const float l = f[k] * 32767.0f, r = f[128 + k] * 32767.0f;
                    pcm[2 * k] = (int16_t)(l > 32767 ? 32767 : l < -32767 ? -32767 : l), pcm[2 * k + 1] = (int16_t)(r > 32767 ? 32767 : r < -32767 ? -32767 : r);
                }
                fd_listen_tap(pcm, 128);
            }
            busy += now() - a;
            rm_block((unsigned)((now() - a) * 1e6), (unsigned)(block * 1e6));     /* for the meter */
        }
        app_unlock();
        if (++n == 344)                                 /* about a second of blocks */
            g_load = (float)(busy / (344 * block)), busy = 0, n = 0;
        next += block;
        if (now() - next > 0.5)                         /* fell far behind (the machine slept): do not try to catch up */
            next = now();
    }
    serve_stop();
    return 0;
}
