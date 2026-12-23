/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* The app as the Move runs it, with its projects on a disk, its threads and its server, and no Move (docs/M0-AUDIT.md
 * 606): what a page does to the projects kept there is checked against this (make app-test). fd-host has no projects of
 * its own, only names for them, so a page that emptied the open project's file passed every check.
 *
 *     fd-apphost DATA_DIR PORT WWW SECONDS [bare]      (bare: without the two hooks that keep the open project, to see the checks fail) */
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "fd.h"
#include "serve.h"

static volatile int g_stop;
static unsigned ms_now(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (unsigned)(t.tv_sec * 1000u + t.tv_nsec / 1000000u);
}
static void *audio(void *arg)
{
    int16_t blk[256];
    (void)arg;
    while (!g_stop)
        fd_audio(blk, 128), usleep(2500);
    return 0;
}
static void idle(const void *project, uint32_t rev) { fd_save_pending_at(project, rev); }      /* as the Move's host_idle */
static void on_signal(int s) { (void)s; g_stop = 1; }
void fd_host_log(const char *line) { fprintf(stderr, "apphost: %s\n", line); }
int main(int argc, char **argv)
{
    static serve_host H = { .name = "move", .idle = idle, .proj = fd_proj_page, .file = fd_proj_file, .file_done = fd_proj_file_done };
    pthread_t th;
    unsigned end;
    char w[200];
    if (argc < 5)
        return 2;
    if (argc > 5)
        H.file = 0, H.file_done = 0;
    signal(SIGTERM, on_signal), signal(SIGINT, on_signal), signal(SIGPIPE, SIG_IGN);
    fd_init(argv[1]);
    if (pthread_create(&th, 0, audio, 0) != 0 || !serve_start(&H, "127.0.0.1", atoi(argv[2]), argv[3]))
        return 1;
    fd_save_elsewhere();
    printf("fd-apphost: ready\n"), fflush(stdout);
    for (end = ms_now() + (unsigned)atoi(argv[4]) * 1000u; !g_stop && (int)(end - ms_now()) > 0;) {
        fd_ui_step(ms_now());
        while (fd_say_take(w, sizeof w))
            ;
        usleep(1000);
    }
    g_stop = 1;
    pthread_join(th, 0);
    serve_stop();
    fd_shutdown();
    return 0;
}
