/* SPDX-License-Identifier: MPL-2.0 */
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
} net_cb;

/* addr: "127.0.0.1" for this machine only, "0.0.0.0" for the local network. www: the folder served. 0: it could not
 * listen there. */
int net_start(const char *addr, int port, const char *www, const net_cb *cb);
void net_poll(int timeout_ms);                                  /* everything the sockets are ready for; call it in a loop */
int net_send(int client, const uint8_t *head, int nhead, const uint8_t *data, int n);  /* one binary message, head then data */
int net_backlog(int client);                                    /* bytes not yet taken by that client; -1: no such client */
void net_stop(void);

#endif
