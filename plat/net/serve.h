/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* Feverdream's engine behind a socket (docs/M0-AUDIT.md 5.1, 5.9): a thread that serves the page's files and, to
 * every WebSocket client, the project, its changes and what moves; and takes their commands. The same code serves a
 * headless engine on a desk (tools/host.c) and the engine on the Move (plat/move). */
#ifndef FD_SERVE_H
#define FD_SERVE_H

/* The host must call fd_cross_run() (core/cross.h) on its audio thread before it makes each block: that is the only
 * way this server reaches the engine. It takes no lock the audio thread takes, and never touches the engine itself. */
typedef struct {
    const char *name;           /* "move", "desk": what the page shows as the engine it is talking to */
    float (*load)(void);        /* the share of a block's time the sound takes, 0..1, or under 0 if unknown */
    void (*idle)(const void *project, uint32_t rev);  /* 0, or: called by the server's thread every few milliseconds, for work that may take a while. project: this thread's own
                                           copy of the project (an fd_project), current to within a tick, or 0 before it has one. The Move saves from it */
    void (*leave)(void);        /* 0, or: a page asked to leave (message 7), as Setup's EXIT does. Called on the server's thread: it may only raise a flag */
    int (*midi)(uint8_t out[][4], int max, int pages);  /* 0, or: the notes a track sends to a device of a page's computer (MIDI To), each its track, then
                                           its three bytes; pages: whether a page is there to take them. Sent to every page (message 138) */
    int (*proj)(int what, const char *name, char *out, int cap);    /* 0, or: the projects kept on the host (messages 9, 10): what 0 lists them as JSON
                                           into out, its length returned; 1 to 9 and 11 ask for one thing done to one (core/app.c fd_proj_page) */
    void (*fm1_in)(int client, const uint8_t *d, int n);    /* 0, or: a page's FM-1 (message 11, its first byte left off; n < 0: that page has gone) */
    int (*fm1_out)(int *client, uint8_t *out, int cap);     /* 0, or: bytes for that FM-1 and the page they go to (message 140); 0 none */
    int (*file)(const char *name, const char *text, int n, int from);     /* 0, or: a project's file a page opens (message 5) becomes a project of its own, beside the open one (core/app.c fd_proj_file) */
    int (*file_done)(int *result, char *why, int cap);      /* .. and how that went. A host with these lets no page put a project in the open one's place (606) */
} serve_host;

/* addr "127.0.0.1": this machine only; "0.0.0.0": the local network. 0: could not listen. Starts its own thread. */
int serve_start(const serve_host *h, const char *addr, int port, const char *www);
void serve_stop(void);
int serve_clients(void);        /* WebSocket clients connected now */

#endif
