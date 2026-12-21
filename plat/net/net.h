/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* A small HTTP and WebSocket server for one thread: it serves a folder of files (the page) and carries binary
 * messages to and from WebSocket clients at /ws. It knows nothing of Feverdream; serve.c gives the messages meaning. */
#ifndef FD_NET_H
#define FD_NET_H

#include <stdint.h>

typedef struct {
    void (*open)(int client);                                   /* a WebSocket client is connected */
    void (*message)(int client, const uint8_t *data, int n);    /* a whole binary message from it */
    void (*close)(int client);
    /* GET /engine: fill out with a line of JSON saying what this host is; returns its length */
    int (*about)(char *out, int cap);
    /* GET /sound/...: the file on this host that the path means, into out; 0: none. It is sent as it is */
    int (*file)(const char *path, char *out, int cap);
    /* GET /lib/...: an answer the host makes up for that path, as a line of JSON it has malloc'd; 0: none */
    char *(*made)(const char *path);
    /* POST /lib.../...: something the host is asked to do with the body sent; the HTTP status to answer with (200,
     * 400, 404, 409), and a line of why in out. 0 where the path is none of its own */
    int (*post)(const char *path, const uint8_t *body, size_t n, char *out, int cap);
    /* a message longer than NET_MSG_MAX, let go as it came: its first bytes (up to 64), so it can be answered; the client stays connected */
    void (*toobig)(int client, const uint8_t *head, int n);
} net_cb;

/* the longest message taken: the longest sound a place holds, four minutes of two channels, as a command (core/cmd.def PAD_SAMPLE: a type byte, the
 * record's 32, the name's 24, then 4 * 2 * 44100 * 240 bytes; core.h FD_SND_SECS_AU), rounded up to 81 MiB. A page sends nothing longer (docs/M0-AUDIT.md 725) */
#define NET_MSG_MAX (81u * 1024u * 1024u)

/* addr: "127.0.0.1" for this machine only, "0.0.0.0" for the local network. www: the folder served. 0: it could not
 * listen there. */
int net_start(const char *addr, int port, const char *www, const net_cb *cb);
void net_poll(int timeout_ms);                                  /* everything the sockets are ready for; call it in a loop */
int net_send(int client, const uint8_t *head, int nhead, const uint8_t *data, int n);  /* one binary message, head then data */
int net_backlog(int client);                                    /* bytes not yet taken by that client; -1: no such client */
void net_stop(void);

#endif
