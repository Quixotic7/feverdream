/* SPDX-License-Identifier: MPL-2.0 */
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
#include "serve.h"

void w_init(void);
float *w_render(int frames);

static pthread_mutex_t g_mu;                            /* made in main, as the Move's host makes its own: the same thread may take it again */
static volatile sig_atomic_t g_stop;
static volatile float g_load;

/* The one lock between the thread that makes the sound and the thread that serves the page: the core's own
 * (app_lock), exactly as on the Move, so that a fault in how the core takes it shows up here, at the desk. */
void app_lock(void) { pthread_mutex_lock(&g_mu); }
void app_unlock(void) { pthread_mutex_unlock(&g_mu); }
static void lock(void) { app_lock(); }
static void unlock(void) { app_unlock(); }
static float load(void) { return g_load; }
static void on_signal(int s) { (void)s; g_stop = 1; }

static double now(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec + (double)t.tv_nsec / 1e9;
}

int main(int argc, char **argv)
{
    static const serve_host H = { "desk", lock, unlock, load };
    const char *www = "web", *addr = "127.0.0.1";
    const double block = 128.0 / FD_SR;
    double next, busy = 0, until = 0;
    int port = 7740, i, n = 0;
    pthread_mutexattr_t ma;
    pthread_mutexattr_init(&ma);
    pthread_mutexattr_settype(&ma, PTHREAD_MUTEX_RECURSIVE);
    pthread_mutex_init(&g_mu, &ma);
    for (i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--port") && i + 1 < argc) port = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--www") && i + 1 < argc) www = argv[++i];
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
        if (t0 < next) {
            const double wait = next - t0;
            struct timespec ts = { (time_t)wait, (long)((wait - (double)(time_t)wait) * 1e9) };
            nanosleep(&ts, 0);
            continue;
        }
        lock();
        {
            const double a = now();
            w_render(128);
            busy += now() - a;
        }
        unlock();
        if (++n == 344)                                 /* about a second of blocks */
            g_load = (float)(busy / (344 * block)), busy = 0, n = 0;
        next += block;
        if (now() - next > 0.5)                         /* fell far behind (the machine slept): do not try to catch up */
            next = now();
    }
    serve_stop();
    return 0;
}
