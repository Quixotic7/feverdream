/* SPDX-License-Identifier: MPL-2.0 */
/* Feverdream's engine behind a socket (docs/M0-AUDIT.md 5.1, 5.9): a thread that serves the page's files and, to
 * every WebSocket client, the project, its changes and what moves; and takes their commands. The same code serves a
 * headless engine on a desk (tools/host.c) and the engine on the Move (plat/move). */
#ifndef FD_SERVE_H
#define FD_SERVE_H

typedef struct {
    const char *name;           /* "move", "desk": what the page shows as the engine it is talking to */
    void (*lock)(void);         /* the engine is held still between these: nothing else changes or plays it */
    void (*unlock)(void);
    float (*load)(void);        /* the share of a block's time the sound takes, 0..1, or under 0 if unknown */
} serve_host;

/* addr "127.0.0.1": this machine only; "0.0.0.0": the local network. 0: could not listen. Starts its own thread. */
int serve_start(const serve_host *h, const char *addr, int port, const char *www);
void serve_stop(void);
int serve_clients(void);        /* WebSocket clients connected now */

#endif
