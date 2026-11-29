/* SPDX-License-Identifier: MPL-2.0 */
/* The engine behind a socket: see serve.h. Every message is binary and begins with a byte saying what it is.
 *
 *   from a client
 *     1  a command: the 32-byte record of core/cmd.h, then its blob if it has one
 *     2  what it is looking at: track, clip, and the clip and step whose locks to show (four 16-bit numbers)
 *     3  send me the whole project again
 *     4  the project as a file, please: the rest is a word saying why, given back with it
 *     5  open this project: a length byte and a word saying why, a length byte and the file's name, then its text
 *
 *   to a client
 *     129  hello: a line of JSON (the host's name, the protocol's number, the lists of names the page needs)
 *     130  the whole project: its revision (four bytes), then its file's text
 *     131  what changed: a delta's text (core/store.c)
 *     132  what moves, about thirty times a second: see tele() below
 *     133  a command was refused: why, in words
 *     134  the project as a file: a length byte and the word that asked for it, then the text
 *     135  a project was opened or not: 1 or 0, then the word and the name as they came
 *
 * The engine is only touched between the host's lock and unlock, and for as short a time as can be managed: a whole
 * project is copied under the lock and turned into text after it. */
#define _GNU_SOURCE
#include <pthread.h>
#include <sched.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "cmd.h"
#include "core.h"
#include "net.h"
#include "serve.h"
#include "view.h"

#define PROTO 1
#define MAXC 12
#define TICK_MS 33
#define SLOW (512 * 1024)       /* a client this far behind is sent no telemetry until it catches up */

#define NTXT 11
#define TXT_CAP 2048
typedef struct { int on, fresh, stale; int16_t t, c, lc, ls; char txt[NTXT][TXT_CAP]; uint16_t tn[NTXT]; } client;
static client K[MAXC];
static serve_host H;
static pthread_t g_thread;
static volatile int g_run, g_nclients;
static fd_project g_copy;       /* the project, copied under the lock, turned into text outside it */

static void put(int cl, int type, const void *data, int n)
{
    const uint8_t h = (uint8_t)type;
    net_send(cl, &h, 1, data, n);
}

/* the whole project to one client: copied now, sent as text */
static void whole(int cl)
{
    char *text;
    size_t n = 0;
    uint8_t head[5] = { 130 };
    uint32_t rev;
    H.lock();
    g_copy = P, rev = fd_rev();
    H.unlock();
    memcpy(head + 1, &rev, 4);
    if ((text = st_to_text(&g_copy, &n)))
        net_send(cl, head, 5, (const uint8_t *)text, (int)n);
    free(text);
}

static int addstr(char *out, int at, int cap, const char *s)
{
    for (; *s && at < cap - 8; s++) {                   /* as a JSON string's inside: these are plain names */
        if (*s == '\n')
            out[at++] = '\\', out[at++] = 'n';
        else if (*s == '"' || *s == '\\')
            out[at++] = '\\', out[at++] = *s;
        else if ((unsigned char)*s >= 32)
            out[at++] = *s;
    }
    return at;
}
static void hello(int cl)
{
    static char j[8192];
    int at;
    H.lock();
    at = snprintf(j, sizeof j, "{\"feverdream\":1,\"proto\":%d,\"host\":\"%s\",\"rev\":%u,\"trignames\":\"", PROTO, H.name, (unsigned)fd_rev());
    at = addstr(j, at, sizeof j, w_trignames());
    at += snprintf(j + at, sizeof j - (size_t)at, "\",\"fninfo\":\"");
    at = addstr(j, at, sizeof j, w_fninfo());
    at += snprintf(j + at, sizeof j - (size_t)at, "\",\"keynames\":\"");
    at = addstr(j, at, sizeof j, w_keynames());
    at += snprintf(j + at, sizeof j - (size_t)at, "\",\"cmds\":\"");
    at = addstr(j, at, sizeof j, w_cmds());
    at += snprintf(j + at, sizeof j - (size_t)at, "\"}");
    H.unlock();
    put(cl, 129, j, at);
}

/* What moves, for one client's chosen track and clip. After the type byte and three of padding, all little-endian:
 * 176 numbers of state, 4 of the compressors' grip, the load, 6 of the newest voice, 512 of the track's scope, 512 of
 * the master's; then 128 bytes of lanes and 132 of the sample's outline; then eleven texts, each a 16-bit length and
 * its bytes: the sound's values, the mix's, the four effects', the three returns' and the master's, the sound's names. */
static int tele(client *k, uint8_t *out, int cap, int words)
{
    const int t = k->t, c = k->c;
    static const int DV[11] = { DV_SOUND, DV_MIX, DV_INS1, DV_INS2, DV_INS3, DV_INS4, DV_DELAY, DV_REVERB, DV_CHORUS, DV_MASTER, -1 };
    float load = H.load ? H.load() : -1;
    int at = 4, i;
    out[0] = 132, out[1] = out[2] = out[3] = 0;
    w_lockstep(k->lc, k->ls);
#define F(src, n) memcpy(out + at, src, sizeof(float) * (n)), at += (int)sizeof(float) * (n)
    F(w_state(), 176);
    F(w_insgr(t), FD_NINS);
    F(&load, 1);
    F(w_live(t), 6);
    F(w_scope(t), FD_SCOPE);
    F(w_scope(FD_NT), FD_SCOPE);
#undef F
    memcpy(out + at, w_lanes(t, c), 128), at += 128;
    memcpy(out + at, w_wave(t), 132), at += 132;
    for (i = 0; i < NTXT; i++) {
        if (words || k->stale) {                        /* the words are the slow part: made afresh every third time, kept between */
            const char *s = DV[i] < 0 ? w_sound(t) : w_params(DV[i] >= DV_DELAY && DV[i] <= DV_MASTER ? 0 : t, DV[i]);
            const size_t n = strlen(s);
            k->tn[i] = (uint16_t)(n < TXT_CAP ? n : TXT_CAP - 1);
            memcpy(k->txt[i], s, k->tn[i]);
        }
        if (at + 2 + k->tn[i] > cap)
            return 0;
        out[at++] = (uint8_t)(k->tn[i] & 255), out[at++] = (uint8_t)(k->tn[i] >> 8);
        memcpy(out + at, k->txt[i], k->tn[i]), at += k->tn[i];
    }
    k->stale = 0;
    return at;
}

/* ------------------------------------------------------------------ what the server calls */
static void on_open(int cl)
{
    if (cl < 0 || cl >= MAXC)
        return;
    memset(&K[cl], 0, sizeof K[cl]);
    K[cl].on = 1, K[cl].fresh = 1, K[cl].stale = 1, K[cl].ls = -1;
    g_nclients++;
}
static void on_close(int cl)
{
    if (cl >= 0 && cl < MAXC && K[cl].on)
        K[cl].on = 0, g_nclients--;
}
static void on_message(int cl, const uint8_t *d, int n)
{
    if (cl < 0 || cl >= MAXC || !K[cl].on || n < 1)
        return;
    switch (d[0]) {
    case 1:
        if (n >= 1 + (int)sizeof(fd_cmd)) {
            fd_cmd k;
            fd_reply r;
            int ok;
            memcpy(&k, d + 1, sizeof k);
            H.lock();
            ok = fd_cmd_apply(&k, n > 1 + (int)sizeof k ? d + 1 + sizeof k : 0, n - 1 - (int)sizeof k, &r);
            H.unlock();
            if (!ok)
                put(cl, 133, r.err, (int)strlen(r.err));
        }
        break;
    case 2:
        if (n >= 9) {
            int16_t v[4];
            memcpy(v, d + 1, 8);
            K[cl].t = (int16_t)(v[0] < 0 ? 0 : v[0] >= FD_NT ? FD_NT - 1 : v[0]);
            K[cl].c = (int16_t)(v[1] < 0 ? 0 : v[1] >= FD_NC ? FD_NC - 1 : v[1]);
            K[cl].lc = (int16_t)(v[2] < 0 ? 0 : v[2] >= FD_NC ? FD_NC - 1 : v[2]);
            K[cl].ls = (int16_t)(v[3] >= FD_NS ? -1 : v[3]);
            K[cl].stale = 1;                            /* another track, clip or step: its words at once */
        }
        break;
    case 3:
        whole(cl);
        break;
    case 4: {
        uint8_t head[66] = { 134 };
        const int wn = n - 1 > 63 ? 63 : n - 1;
        char *text;
        size_t tn = 0;
        head[1] = (uint8_t)wn;
        memcpy(head + 2, d + 1, (size_t)wn);
        H.lock();
        g_copy = P;
        H.unlock();
        if ((text = st_to_text(&g_copy, &tn)))
            net_send(cl, head, 2 + wn, (const uint8_t *)text, (int)tn);
        free(text);
        break;
    }
    case 5: {
        const int wn = n > 1 ? d[1] : 0, nn = n > 2 + wn ? d[2 + wn] : 0, at = 3 + wn + nn;
        const fd_cmd k = { FC_PROJECT_LOAD, FD_CF_CONT, 0, -1, -1, -1, -1, 0, 0, 0, 0 };
        uint8_t head[1 + 1 + 1 + 255 + 1 + 255];
        int ok = 0, hn = 0;
        if (at > n)
            break;
        H.lock();
        ok = fd_cmd_apply(&k, d + at, n - at, 0);
        H.unlock();
        head[hn++] = 135, head[hn++] = (uint8_t)ok;
        memcpy(head + hn, d + 1, (size_t)(1 + wn)), hn += 1 + wn;
        memcpy(head + hn, d + 2 + wn, (size_t)(1 + nn)), hn += 1 + nn;
        net_send(cl, head, hn, 0, 0);
        break;
    }
    default:
        break;
    }
}
static int on_about(char *out, int cap)
{
    return snprintf(out, (size_t)cap, "{\"feverdream\":1,\"proto\":%d,\"host\":\"%s\"}\n", PROTO, H.name);
}

/* thirty times a second: what changed to everyone, then what moves to each */
static void tick(void)
{
    static uint8_t buf[TXT_CAP * NTXT + 8192];
    static unsigned count;
    char *delta;
    size_t dn = 0;
    int i, all;
    for (i = 0; i < MAXC; i++)
        if (K[i].on && K[i].fresh) {
            K[i].fresh = 0;
            hello(i);
            whole(i);
        }
    H.lock();
    delta = fd_delta_text(&dn);
    H.unlock();
    all = delta && dn < 64 && strstr(delta, "\"all\":1");
    for (i = 0; i < MAXC && delta; i++)
        if (K[i].on) {
            if (all)
                whole(i);
            else
                put(i, 131, delta, (int)dn);
        }
    count++;
    for (i = 0; i < MAXC; i++)
        if (K[i].on && net_backlog(i) < SLOW) {
            int n;
            H.lock();
            n = tele(&K[i], buf, sizeof buf, (count + (unsigned)i) % 3 == 0 || delta != 0);
            H.unlock();
            if (n)
                net_send(i, buf, n, 0, 0);
        }
    free(delta);
}

static long now_ms(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (long)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}
static void *run(void *arg)
{
    long next = now_ms();
    (void)arg;
#ifdef __linux__
    {   /* on the Move the sound has core 3 to itself: this thread stays on the other three */
        cpu_set_t set;
        CPU_ZERO(&set);
        CPU_SET(0, &set), CPU_SET(1, &set), CPU_SET(2, &set);
        sched_setaffinity(0, sizeof set, &set);
        pthread_setname_np(pthread_self(), "fd-serve");
    }
#endif
    while (g_run) {
        const long now = now_ms();
        if (now >= next) {
            tick();
            next = now + TICK_MS;
        }
        net_poll((int)(next - now_ms() > 0 ? next - now_ms() : 0));
    }
    net_stop();
    return 0;
}

int serve_start(const serve_host *h, const char *addr, int port, const char *www)
{
    static const net_cb cb = { on_open, on_message, on_close, on_about };
    H = *h;
    if (!net_start(addr, port, www, &cb))
        return 0;
    g_run = 1;
    if (pthread_create(&g_thread, 0, run, 0) != 0) {
        g_run = 0;
        net_stop();
        return 0;
    }
    return 1;
}
void serve_stop(void)
{
    if (!g_run)
        return;
    g_run = 0;
    pthread_join(g_thread, 0);
}
int serve_clients(void) { return g_nclients; }
