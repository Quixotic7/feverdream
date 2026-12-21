/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* The server of net.h. One thread, poll(), no library: plain HTTP/1.1 GET for files and the WebSocket upgrade of
 * RFC 6455 (which needs SHA-1 and base64, both below). Every connection has a growing buffer in and a queue out;
 * nothing here blocks. A request is answered and its connection closed, except the one that becomes a WebSocket.
 *
 * Limits, all refused rather than trusted: a request header of 8 KB, a message of NET_MSG_MAX (four minutes of sound; a longer one is let go as it comes, and
 * said, and the link stays: 725),
 * twelve connections, paths with ".." or a backslash. */
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <sys/socket.h>
#include <sys/stat.h>

#include "net.h"

#define MAXC 12
#define HDR_MAX 8192
#define POST_MAX (64u * 1024 * 1024 + 4096)                /* the most a POST may carry: a sound file */
#define MSG_MAX NET_MSG_MAX
#ifndef MSG_NOSIGNAL
#define MSG_NOSIGNAL 0
#endif

typedef struct {
    int fd, ws, dying;                  /* dying: close once the queue out is empty */
    int64_t seen;                       /* when anything last came or went on it, in ms (599) */
    char cors[80];                      /* the page elsewhere that this answer may be read by: one on this very computer, asking for a library (http) */
    uint8_t *in, *out, *msg;            /* bytes read and not yet used; bytes to write; a message being put together */
    size_t nin, cin, nout, cout, sent, nmsg, cmsg;
    uint64_t skip;                      /* a message too long, being let go: the bytes of its frame still to come (725) */
    int dropping, dfin;                 /* .. its frames are let go until its last; this frame is its last */
    uint8_t dmask[4], dhead[64];        /* .. the frame's mask, and the message's first bytes, to answer it by */
    size_t dn, dat;                     /* .. how many of those; where in the frame the next byte is */
} conn;

#define IDLE_MS 15000                  /* a place that is no page's link, and says nothing for so long, is given to the next who asks */
static conn C[MAXC];
static int64_t now_ms(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (int64_t)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}
static int g_listen = -1;
static char g_www[512];
static net_cb g_cb;

/* ------------------------------------------------------------------ SHA-1 and base64, for the handshake only */
static uint32_t rol(uint32_t v, int n) { return v << n | v >> (32 - n); }
static void sha1(const uint8_t *data, size_t n, uint8_t out[20])
{
    uint32_t h[5] = { 0x67452301, 0xEFCDAB89, 0x98BADCFE, 0x10325476, 0xC3D2E1F0 }, w[80];
    uint8_t buf[128];
    const size_t total = (n + 9 + 63) / 64 * 64;
    size_t off;
    int i;
    for (off = 0; off < total; off += 64) {
        uint32_t a, b, c, d, e;
        for (i = 0; i < 64; i++) {                      /* the message, a 1 bit, zeros, its length in bits */
            const size_t k = off + (size_t)i;
            buf[i] = k < n ? data[k] : k == n ? 0x80 : k >= total - 8 ? (uint8_t)((uint64_t)n * 8 >> (8 * (total - 1 - k))) : 0;
        }
        for (i = 0; i < 16; i++)
            w[i] = (uint32_t)buf[i * 4] << 24 | (uint32_t)buf[i * 4 + 1] << 16 | (uint32_t)buf[i * 4 + 2] << 8 | buf[i * 4 + 3];
        for (; i < 80; i++)
            w[i] = rol(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
        a = h[0], b = h[1], c = h[2], d = h[3], e = h[4];
        for (i = 0; i < 80; i++) {
            const uint32_t f = i < 20 ? (b & c) | (~b & d) : i < 40 ? b ^ c ^ d : i < 60 ? (b & c) | (b & d) | (c & d) : b ^ c ^ d;
            const uint32_t k = i < 20 ? 0x5A827999 : i < 40 ? 0x6ED9EBA1 : i < 60 ? 0x8F1BBCDC : 0xCA62C1D6;
            const uint32_t t = rol(a, 5) + f + e + k + w[i];
            e = d, d = c, c = rol(b, 30), b = a, a = t;
        }
        h[0] += a, h[1] += b, h[2] += c, h[3] += d, h[4] += e;
    }
    for (i = 0; i < 20; i++)
        out[i] = (uint8_t)(h[i / 4] >> (24 - 8 * (i % 4)));
}
static void b64(const uint8_t *in, int n, char *out)
{
    static const char T[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    int i, o = 0;
    for (i = 0; i < n; i += 3) {
        const uint32_t v = (uint32_t)in[i] << 16 | (uint32_t)(i + 1 < n ? in[i + 1] : 0) << 8 | (uint32_t)(i + 2 < n ? in[i + 2] : 0);
        out[o++] = T[v >> 18 & 63], out[o++] = T[v >> 12 & 63];
        out[o++] = i + 1 < n ? T[v >> 6 & 63] : '=', out[o++] = i + 2 < n ? T[v & 63] : '=';
    }
    out[o] = 0;
}

/* ------------------------------------------------------------------ connections */
static int grow(uint8_t **p, size_t *cap, size_t need)
{
    uint8_t *q;
    size_t c = *cap ? *cap : 4096;
    if (need <= *cap)
        return 1;
    while (c < need)
        c *= 2;
    if (!(q = realloc(*p, c)))
        return 0;
    *p = q, *cap = c;
    return 1;
}
static int grow_to(uint8_t **p, size_t *cap, size_t need)     /* exactly so much, for one long frame: twice a sound is no room to waste */
{
    uint8_t *q;
    if (need <= *cap)
        return 1;
    if (!(q = realloc(*p, need)))
        return 0;
    *p = q, *cap = need;
    return 1;
}
static void drop(int i)
{
    conn *c = &C[i];
    if (c->fd < 0)
        return;
    if (c->ws && g_cb.close)
        g_cb.close(i);
    close(c->fd);
    free(c->in), free(c->out), free(c->msg);
    memset(c, 0, sizeof *c);
    c->fd = -1;
}
static int queue(conn *c, const void *data, size_t n)
{
    if (c->sent && c->sent == c->nout)
        c->sent = c->nout = 0;
    if (!grow(&c->out, &c->cout, c->nout + n))
        return 0;
    memcpy(c->out + c->nout, data, n);
    c->nout += n;
    return 1;
}
static void reply(conn *c, const char *status, const char *type, const void *body, size_t n)
{
    char h[400];
    const int hn = snprintf(h, sizeof h, "HTTP/1.1 %s\r\nContent-Type: %s\r\nContent-Length: %zu\r\nCache-Control: no-cache\r\n%s%s%sConnection: close\r\n\r\n", status, type, n,
                            c->cors[0] ? "Access-Control-Allow-Origin: " : "", c->cors, c->cors[0] ? "\r\nVary: Origin\r\n" : "");
    queue(c, h, (size_t)hn);
    if (n)
        queue(c, body, n);
    c->dying = 1;
}

static const char *type_of(const char *path)
{
    const char *e = strrchr(path, '.');
    if (!e) return "application/octet-stream";
    if (!strcmp(e, ".html")) return "text/html; charset=utf-8";
    if (!strcmp(e, ".js") || !strcmp(e, ".mjs")) return "text/javascript; charset=utf-8";
    if (!strcmp(e, ".wasm")) return "application/wasm";
    if (!strcasecmp(e, ".wav")) return "audio/wav";
    if (!strcmp(e, ".json")) return "application/json";
    if (!strcmp(e, ".css")) return "text/css";
    if (!strcmp(e, ".png")) return "image/png";
    if (!strcmp(e, ".jpg")) return "image/jpeg";
    if (!strcmp(e, ".mp4")) return "video/mp4";         /* LIGHTHOUSE's films (docs/M0-AUDIT.md 169) */
    return "application/octet-stream";
}

/* a header's value, or 0; the header block is ended with a 0 */
static const char *header(const char *req, const char *name);
/* May the page that sent this ask for things to be done? A browser names the page a request comes from (Origin): one this host served (its own name in
 * Host), or one of the computer the browser runs on. None named: no browser's page (a program, a test). Any other page is turned away: a POST
 * since 88, the socket since 569. *o, *on: the page's name, its length (0, 0: none named) */
/* Is the name the request asks this host by one that a page elsewhere could not have had pointed here? A web page can have its own name answer with the Move's address, and is
 * then, to a browser, the Move's own page (docs/M0-AUDIT.md 597). An address, localhost, a name with no dot in it and the endings kept for home networks are nobody's
 * to point; any other name is turned away, for everything. No Host: no browser */
static int host_ok(const char *req)
{
    static const char *const END[] = { ".local", ".lan", ".home", ".internal", ".localdomain", ".home.arpa", ".fritz.box" };
    const char *h = header(req, "Host");
    size_t n, i;
    if (!h)
        return 1;
    n = strcspn(h, "\r\n ");
    if (n && h[0] == '[')                               /* an address of the long kind */
        return 1;
    for (i = 0; i < n && h[i] != ':'; i++)
        ;
    n = i;
    if (n && h[n - 1] == '.')
        n--;
    if (strspn(h, "0123456789.") >= n || !memchr(h, '.', n))
        return 1;
    for (i = 0; i < sizeof END / sizeof END[0]; i++)
        if (n > strlen(END[i]) && !strncasecmp(h + n - strlen(END[i]), END[i], strlen(END[i])))
            return 1;
    return 0;
}
static int page_ok(const char *req, const char **o, size_t *on)
{
    const char *h = header(req, "Host"), *p;
    const size_t hl = h ? strcspn(h, "\r\n ") : 0;
    size_t n;
    *o = header(req, "Origin"), *on = *o ? strcspn(*o, "\r\n ") : 0;
    if (!*o)
        return 1;
    if ((!strncmp(*o, "http://localhost", 16) || !strncmp(*o, "http://127.0.0.1", 16)) && (*on == 16 || (*o)[16] == ':'))
        return 1;
    n = !strncmp(*o, "http://", 7) ? 7 : !strncmp(*o, "https://", 8) ? 8 : 0, p = *o + n;
    return n && h && hl && *on == hl + n && !strncasecmp(p, h, hl);
}
static const char *header(const char *req, const char *name)
{
    const size_t n = strlen(name);
    const char *p = req;
    while ((p = strstr(p, "\r\n"))) {
        p += 2;
        if (!strncasecmp(p, name, n) && p[n] == ':') {
            p += n + 1;
            while (*p == ' ')
                p++;
            return p;
        }
    }
    return 0;
}

static void http(int i)
{
    conn *c = &C[i];
    char *req = (char *)c->in, *end, path[1024], full[1600];
    const char *key, *up;
    if (c->nin < 4 || !(end = memmem(c->in, c->nin, "\r\n\r\n", 4))) {
        if (c->nin > HDR_MAX)
            drop(i);
        return;
    }
    if (end - req > HDR_MAX) {
        drop(i);
        return;
    }
    end[2] = 0;                                         /* the header block as one string */
    if (!host_ok(req)) {
        static const char SAY[] = "This is not a name Feverdream answers to. Open it as move.local, or by the Move's number on your network.\n";
        reply(c, "403 Forbidden", "text/plain", SAY, sizeof SAY - 1);
        return;
    }
    if (!strncmp(req, "POST ", 5)) {
        /* POST (docs/M0-AUDIT.md 88): something written into the person's own sample library. The whole body is
         * waited for; then only a page this host served, or one of the computer its browser runs on, is heard: a
         * browser sends a page's origin with every POST, and any other page's is turned away before anything is done. */
        const char *cl = header(req, "Content-Length"), *o;
        size_t on;
        const int from_ok = page_ok(req, &o, &on);
        const size_t len = cl ? (size_t)strtoul(cl, 0, 10) : 0, hn = (size_t)(end + 4 - req);
        char out[200] = "";
        int st = 0;
        if (len > POST_MAX) {
            reply(c, "413 Payload Too Large", "text/plain", "too large\n", 10);
            return;
        }
        if (o && !from_ok) {                            /* (before its body is waited for: nobody else's sixty megabytes are kept, 599) */
            reply(c, "403 Forbidden", "text/plain", "not from that page\n", 19);
            return;
        }
        if (c->nin < hn + len) {                        /* more of it is to come */
            end[2] = '\r';
            return;
        }
        c->cors[0] = 0;
        if (o) {
            if (!from_ok || on >= sizeof c->cors) {
                reply(c, "403 Forbidden", "text/plain", "not from that page\n", 19);
                return;
            }
            memcpy(c->cors, o, on), c->cors[on] = 0;
        }
        if (sscanf(req, "POST %1023s", path) == 1 && !strstr(path, "..") && !strchr(path, '\\') && !strchr(path, '?') && path[0] == '/' && g_cb.post)
            st = g_cb.post(path, (const uint8_t *)end + 4, len, out, (int)sizeof out);
        reply(c, st == 200 ? "200 OK" : st == 409 ? "409 Conflict" : st == 400 ? "400 Bad Request" : "404 Not Found", "text/plain", out, strlen(out));
        return;
    }
    if (sscanf(req, "GET %1023s", path) != 1) {
        reply(c, "405 Method Not Allowed", "text/plain", "GET and POST only\n", 18);
        return;
    }
    if (strchr(path, '?'))
        *strchr(path, '?') = 0;
    key = header(req, "Sec-WebSocket-Key"), up = header(req, "Upgrade");
    if (!strcmp(path, "/ws") && key && up && !strncasecmp(up, "websocket", 9)) {
        static const char GUID[] = "258EAFA5-E914-47DA-95CA-C5AB0DC85B11";
        char cat[128], acc[32], h[256];
        uint8_t dig[20];
        const size_t kn = strcspn(key, "\r\n ");
        const char *o;
        size_t on;
        int hn;
        if (!page_ok(req, &o, &on)) {                   /* a page of somewhere else, open in a browser on this network: the socket takes orders, so it is not opened (569) */
            reply(c, "403 Forbidden", "text/plain", "not from that page\n", 19);
            return;
        }
        if (kn > 64) {
            drop(i);
            return;
        }
        memcpy(cat, key, kn);
        memcpy(cat + kn, GUID, sizeof GUID);
        sha1((const uint8_t *)cat, kn + sizeof GUID - 1, dig);
        b64(dig, 20, acc);
        hn = snprintf(h, sizeof h, "HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Accept: %s\r\n\r\n", acc);
        queue(c, h, (size_t)hn);
        c->nin -= (size_t)(end + 4 - req);
        memmove(c->in, end + 4, c->nin);
        c->ws = 1;
        if (g_cb.open)
            g_cb.open(i);
        return;
    }
    if (!strcmp(path, "/engine")) {
        char body[512];
        const int n = g_cb.about ? g_cb.about(body, sizeof body) : 0;
        reply(c, n > 0 ? "200 OK" : "404 Not Found", "application/json", body, n > 0 ? (size_t)n : 0);
        return;
    }
    if (strstr(path, "..") || strchr(path, '\\') || path[0] != '/') {
        reply(c, "400 Bad Request", "text/plain", "no\n", 3);
        return;
    }
    /* The sample libraries may be read by a page that this host did not serve, if that page comes from the computer
     * its browser runs on (docs/M0-AUDIT.md 63): Feverdream's own page run from a desk, wanting the Move's sounds.
     * Any other page is told nothing more than before, and its browser keeps the answer from it. */
    c->cors[0] = 0;
    if (!strncmp(path, "/lib/", 5) || !strncmp(path, "/libfile/", 9)) {
        const char *o = header(req, "Origin");
        const size_t on = o ? strcspn(o, "\r\n ") : 0;
        if (o && on < sizeof c->cors && (!strncmp(o, "http://localhost", 16) || !strncmp(o, "http://127.0.0.1", 16)) && (on == 16 || o[16] == ':'))
            memcpy(c->cors, o, on), c->cors[on] = 0;
    }
    if (!strncmp(path, "/lib/", 5) || !strcmp(path, "/report")) {      /* a listing the host makes up, or its newest SAVE REPORT (docs/DEVICES-PLAN.md 8) */
        char *body = g_cb.made ? g_cb.made(path) : 0;
        if (body)
            reply(c, "200 OK", "application/json", body, strlen(body));
        else
            reply(c, "404 Not Found", "text/plain", "not here\n", 9);
        free(body);
        return;
    }
    if (!strncmp(path, "/sound/", 7) || !strncmp(path, "/libfile/", 9)) {      /* not of the folder served: a file the host itself names */
        if (!g_cb.file || !g_cb.file(path, full, sizeof full)) {
            reply(c, "404 Not Found", "text/plain", "not here\n", 9);
            return;
        }
    } else
        snprintf(full, sizeof full, "%s%s", g_www, !strcmp(path, "/") ? "/index.html" : path);
    {
        struct stat st;
        FILE *f = stat(full, &st) == 0 && S_ISREG(st.st_mode) && st.st_size < 32 * 1024 * 1024 ? fopen(full, "rb") : 0;
        uint8_t *body = f ? malloc((size_t)st.st_size + 1) : 0;
        if (body && fread(body, 1, (size_t)st.st_size, f) == (size_t)st.st_size)
            reply(c, "200 OK", type_of(full), body, (size_t)st.st_size);
        else
            reply(c, "404 Not Found", "text/plain", "not here\n", 9);
        free(body);
        if (f)
            fclose(f);
    }
}

/* the bytes of a message too long, let go as they come; its first kept. 1: its last frame is over */
static int letgo(conn *c)
{
    const size_t n = c->nin < c->skip ? c->nin : (size_t)c->skip;
    size_t k;
    for (k = 0; k < n && c->dn < sizeof c->dhead; k++)
        c->dhead[c->dn++] = c->in[k] ^ c->dmask[(c->dat + k) & 3];
    c->dat += n, c->skip -= n, c->nin -= n;
    memmove(c->in, c->in + n, c->nin);
    return !c->skip && c->dfin;
}
/* whole frames out of the buffer: data frames are joined into messages and handed up; a ping is answered */
static void frames(int i)
{
    conn *c = &C[i];
    for (;;) {
        const uint8_t *p;
        if (c->skip) {                                  /* (a message too long, as it comes: 725) */
            if (!letgo(c))
                return;
            c->dropping = 0;
            if (g_cb.toobig)
                g_cb.toobig(i, c->dhead, (int)c->dn);
            if (c->fd < 0)
                return;
            if (c->cin > 1024 * 1024 && c->nin < 65536) {      /* (what a long message left is given back) */
                free(c->in), c->in = 0, c->cin = 0;
                if (!grow(&c->in, &c->cin, c->nin + 65536 + 1)) {
                    drop(i);
                    return;
                }
            }
            continue;
        }
        p = c->in;
        uint64_t len;
        size_t hdr = 2, k;
        int fin, op;
        uint8_t mask[4];
        if (c->nin < 2)
            return;
        fin = p[0] & 0x80, op = p[0] & 0x0F, len = p[1] & 0x7F;
        if (!(p[1] & 0x80)) {                           /* a client must mask what it sends */
            drop(i);
            return;
        }
        if (len == 126) {
            if (c->nin < 4)
                return;
            len = (uint64_t)p[2] << 8 | p[3], hdr = 4;
        } else if (len == 127) {
            if (c->nin < 10)
                return;
            for (len = 0, k = 2; k < 10; k++)
                len = len << 8 | p[k];
            hdr = 10;
        }
        if (c->nin < hdr + 4)
            return;
        memcpy(mask, p + hdr, 4);
        if ((op == 0x0 || op == 0x1 || op == 0x2) && (c->dropping || len > MSG_MAX || c->nmsg + len > MSG_MAX)) {
            if (!c->dropping) {                         /* a message too long: what came of it is kept as its first bytes, the rest let go as it comes, and it is said (725) */
                c->dn = c->nmsg < sizeof c->dhead ? c->nmsg : sizeof c->dhead;
                memcpy(c->dhead, c->msg, c->dn);
                c->nmsg = 0, c->dropping = 1;
            }
            memcpy(c->dmask, mask, 4);
            c->skip = len, c->dfin = fin != 0, c->dat = 0;
            c->nin -= hdr + 4;
            memmove(c->in, c->in + hdr + 4, c->nin);
            if (!len) {                                 /* (an empty last frame: said at once) */
                c->skip = 0;
                if (fin) {
                    c->dropping = 0;
                    if (g_cb.toobig)
                        g_cb.toobig(i, c->dhead, (int)c->dn);
                    if (c->fd < 0)
                        return;
                }
            }
            continue;
        }
        if (len > MSG_MAX) {                            /* (a ping or a close that long: nobody's) */
            drop(i);
            return;
        }
        if (c->nin < hdr + 4 + len) {
            if (len > 65536 && !grow_to(&c->in, &c->cin, hdr + 4 + len + 65536 + 1)) {
                drop(i);
                return;
            }
            return;
        }
        hdr += 4;
        if (op == 0x8) {                                /* close */
            drop(i);
            return;
        }
        if (op == 0x9) {                                /* ping: the same bytes back as a pong */
            uint8_t h[2] = { 0x8A, (uint8_t)(len < 126 ? len : 0) }, body[125];
            if (len < 126) {
                for (k = 0; k < len; k++)
                    body[k] = p[hdr + k] ^ mask[k & 3];
                queue(c, h, 2), queue(c, body, (size_t)len);
            }
        } else if (op == 0x0 || op == 0x1 || op == 0x2) {
            if (fin && !c->nmsg) {                      /* a message of one frame, the page's way: handed up where it lies, not copied (a sound of four minutes is 85 MB) */
                uint8_t *const q = c->in + hdr;
                for (k = 0; k < len; k++)
                    q[k] ^= mask[k & 3];
                if (g_cb.message)
                    g_cb.message(i, q, (int)len);
                if (c->fd < 0)
                    return;
                c->nin -= hdr + (size_t)len;
                memmove(c->in, c->in + hdr + len, c->nin);
                if (c->cin > 1024 * 1024 && c->nin < 65536) {
                    uint8_t *small = malloc(c->nin + 65536 + 1);
                    if (small)
                        memcpy(small, c->in, c->nin), free(c->in), c->in = small, c->cin = c->nin + 65536 + 1;
                }
                continue;
            }
            if (!grow(&c->msg, &c->cmsg, c->nmsg + (size_t)len + 1)) {
                drop(i);
                return;
            }
            for (k = 0; k < len; k++)
                c->msg[c->nmsg + k] = p[hdr + k] ^ mask[k & 3];
            c->nmsg += (size_t)len;
            if (fin) {
                const size_t n = c->nmsg;
                c->nmsg = 0;
                if (g_cb.message)
                    g_cb.message(i, c->msg, (int)n);
                if (c->fd < 0)                          /* the handler may have ended it */
                    return;
            }
        }
        c->nin -= hdr + (size_t)len;
        memmove(c->in, c->in + hdr + len, c->nin);
    }
}

int net_send(int client, const uint8_t *head, int nhead, const uint8_t *data, int n)
{
    conn *c;
    const uint64_t len = (uint64_t)nhead + (uint64_t)n;
    uint8_t h[10];
    int hn = 2;
    if (client < 0 || client >= MAXC || C[client].fd < 0 || !C[client].ws)
        return 0;
    c = &C[client];
    h[0] = 0x82;
    if (len < 126)
        h[1] = (uint8_t)len;
    else if (len < 65536)
        h[1] = 126, h[2] = (uint8_t)(len >> 8), h[3] = (uint8_t)len, hn = 4;
    else {
        int k;
        h[1] = 127, hn = 10;
        for (k = 0; k < 8; k++)
            h[2 + k] = (uint8_t)(len >> (56 - 8 * k));
    }
    return queue(c, h, (size_t)hn) && (!nhead || queue(c, head, (size_t)nhead)) && (!n || queue(c, data, (size_t)n));
}

int net_backlog(int client)
{
    return client < 0 || client >= MAXC || C[client].fd < 0 ? -1 : (int)(C[client].nout - C[client].sent);
}

int net_start(const char *addr, int port, const char *www, const net_cb *cb)
{
    struct sockaddr_in sa;
    int i, one = 1;
    for (i = 0; i < MAXC; i++)
        C[i].fd = -1;
    g_cb = *cb;
    snprintf(g_www, sizeof g_www, "%s", www);
    if ((g_listen = socket(AF_INET, SOCK_STREAM, 0)) < 0)
        return 0;
    setsockopt(g_listen, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
    memset(&sa, 0, sizeof sa);
    sa.sin_family = AF_INET, sa.sin_port = htons((uint16_t)port);
    if (inet_pton(AF_INET, addr, &sa.sin_addr) != 1 || bind(g_listen, (struct sockaddr *)&sa, sizeof sa) != 0 || listen(g_listen, 8) != 0) {
        close(g_listen);
        g_listen = -1;
        return 0;
    }
    fcntl(g_listen, F_SETFL, fcntl(g_listen, F_GETFL, 0) | O_NONBLOCK);
    return 1;
}

void net_stop(void)
{
    int i;
    for (i = 0; i < MAXC; i++)
        drop(i);
    if (g_listen >= 0)
        close(g_listen);
    g_listen = -1;
}

void net_poll(int timeout_ms)
{
    struct pollfd pf[MAXC + 1];
    int map[MAXC + 1], n = 0, i;
    const int64_t t0 = now_ms();
    if (g_listen < 0)
        return;
    for (i = 0; i < MAXC; i++)
        if (C[i].fd >= 0 && !C[i].ws && t0 - C[i].seen > IDLE_MS)
            drop(i);
    pf[n].fd = g_listen, pf[n].events = POLLIN, map[n++] = -1;
    for (i = 0; i < MAXC; i++)
        if (C[i].fd >= 0) {
            pf[n].fd = C[i].fd, pf[n].events = (short)(POLLIN | (C[i].nout > C[i].sent ? POLLOUT : 0)), map[n++] = i;
        }
    if (poll(pf, (nfds_t)n, timeout_ms) <= 0)
        return;
    if (pf[0].revents & POLLIN) {
        const int fd = accept(g_listen, 0, 0);
        if (fd >= 0) {
            int one = 1;
            for (i = 0; i < MAXC && C[i].fd >= 0; i++)
                ;
            if (i == MAXC) {                            /* every place taken: the one that has been quiet longest, if it is no page's link and has been for a second (599) */
                int k, old = -1;
                for (k = 0; k < MAXC; k++)
                    if (!C[k].ws && t0 - C[k].seen > 1000 && (old < 0 || C[k].seen < C[old].seen))
                        old = k;
                if (old >= 0)
                    drop(old), i = old;
            }
            if (i == MAXC)
                close(fd);
            else {
                fcntl(fd, F_SETFL, fcntl(fd, F_GETFL, 0) | O_NONBLOCK);
                setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one);
#ifdef SO_NOSIGPIPE
                setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &one, sizeof one);
#endif
                memset(&C[i], 0, sizeof C[i]);
                C[i].fd = fd, C[i].seen = t0;
            }
        }
    }
    for (n--; n > 0; n--) {
        conn *c;
        i = map[n];
        c = &C[i];
        if (c->fd < 0)
            continue;
        if (pf[n].revents & (POLLERR | POLLHUP | POLLNVAL) && !(pf[n].revents & POLLIN)) {
            drop(i);
            continue;
        }
        if (pf[n].revents & POLLIN) {
            ssize_t r;
            if (!grow(&c->in, &c->cin, c->nin + 65536 + 1)) {
                drop(i);
                continue;
            }
            if (c->dying)
                c->nin = 0;                             /* (answered already, its answer still going: what it goes on sending is read and let go, 599) */
            r = recv(c->fd, c->in + c->nin, 65536, 0);
            if (r > 0)
                c->seen = t0;
            if (r == 0 || (r < 0 && errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR)) {
                drop(i);
                continue;
            }
            if (r > 0) {
                c->nin += (size_t)r;
                c->in[c->nin] = 0;
                if (c->ws)
                    frames(i);
                else if (!c->dying) {
                    http(i);
                    if (c->fd >= 0 && c->ws && c->nin)  /* frames that came in with the handshake */
                        frames(i);
                }
            }
            if (c->fd < 0)
                continue;
        }
        if (c->nout > c->sent) {
            const ssize_t w = send(c->fd, c->out + c->sent, c->nout - c->sent, MSG_NOSIGNAL);
            if (w > 0)
                c->sent += (size_t)w;
            else if (w < 0 && errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR) {
                drop(i);
                continue;
            }
        }
        if (c->dying && c->nout == c->sent)
            drop(i);
    }
}
