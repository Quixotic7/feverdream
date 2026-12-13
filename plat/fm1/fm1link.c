/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* The FM-1 over Wi-Fi, the host's side (fm1link.h). Timings are RemoteFM1's for a TCP link (docs/PROTOCOL.md section
 * 10): SESSION sent once with a keepalive of 10 s; a PANEL_R is waited for 6 s and a FRAME_ACK 5 s, as TCP's own
 * retransmissions can stall a second or more; one frame of at most 14,000 bytes of tiles in flight. */
#include "fm1link.h"

#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

#include "../../core/core.h"
#include "../../core/fm1.h"
#include "fm1pipe.h"
#include "rfm_wire.h"

#define SEARCH_MS 2000u
#define CONNECT_MS 3000u
#define LINK_MS 12000u                  /* from the connection to the session's ACK */
#define PANEL_MS 6000u
#define ACK_MS 5000u
#define FRAME_MS 33u
#define LEDS_MIN_MS 10u                 /* the key lights go out as they change, not with the screen's frames */
#define STATS_MS 10000u                 /* the frames' round trips logged this often while linked */
#define LEDS_MS 1000u
#define KEEPALIVE 10000u
#define AVOID_MS 30000u                 /* an address that failed is left alone this long (the remembered one: 4 s) */
#define AVOID_LAST_MS 4000u
/* an FM-1 on a page's computer over Bluetooth MIDI (fm1pipe.h; PROTOCOL.md section 1): a few KB/s (more with its fast
 * radio, caps bit8), and its input loses whole messages past ~4 KB unacknowledged. One frame in flight, of at most
 * 1,500 bytes of tiles (3,000 with the fast radio), as soon as the one before is acknowledged. A screen that takes
 * several frames is latched and sent whole before the next is drawn, each frame of it held (TILES' HOLD) but its last,
 * so the FM-1 shows whole screens as fast as the link carries them (a screen that never stops changing would
 * otherwise be held for ever, and shown only by the FM-1's own 1.5 s timeout). The lights at most twenty times a second */
#define BLE_TILES 1500u
#define BLE_TILES_FAST 3000u
#define BLE_FRAME_MS 20u
#define BLE_LEDS_MS 50u

static struct {
    int state;
    char dir[400];
    uint16_t udp_port;
    int udp, tcp, hello_ok;
    uint32_t pgen, pavoid;              /* through a page's computer (fm1pipe.h): its generation, 0 not; one that failed, left 4 s */
    uint32_t pavoid_until;
    int hold;                           /* and takes TILES' HOLD */
    int ble;                            /* that page's FM-1 is on Bluetooth MIDI: paced as BLE_* says */
    int ble_fast;                       /* with its fast radio (caps bit8) */
    int snapping;                       /* a latched screen part sent (snap): the rest goes before another is drawn */
    uint16_t snap[RFM_W * RFM_H];
    uint32_t t_search, t_conn, t_panel, t_ack, t_frame, t_leds, now;
    char last_ip[40];
    int last_port;
    char ip[40], name[24];
    int port, body_max, in_flight, max_flight, master_hi;
    uint32_t t_sent[4], t_stats, rtt_sum, rtt_max, rtt_n, n_ev_frame;
    uint32_t t_poll, gap_max, n_same;
    uint32_t draw_us, draw_max, draw_n;  /* how long the screen took to draw (fd_fm1, the engine locked for most of it) */   /* the longest wait between two polls; draws that changed nothing */
    char avoid_ip[40];
    uint32_t avoid_until;
    uint32_t seq;
    rfm_reader_t rd;
    uint8_t out[48 * 1024];
    size_t out_n;
    rfm_screen_t scr;
    uint16_t want[RFM_W * RFM_H];
    uint8_t leds[FM1_NLED], leds_sent[FM1_NLED];
    int green, green_sent, leds_ever;
    fm1_ev evq[128];
    int nev;
    fm1link_status st;
} L = {.udp = -1, .tcp = -1, .master_hi = -1};

void (*fm1link_log)(const char *line);
static void note(const char *what)
{
    if (fm1link_log)
        fm1link_log(what);
    else
        fprintf(stderr, "fm1: %s\n", what);
}

static void nonblock(int fd) { fcntl(fd, F_SETFL, fcntl(fd, F_GETFL, 0) | O_NONBLOCK); }

static void remember_load(void)
{
    char path[460];
    FILE *f;
    if (!L.dir[0])
        return;
    snprintf(path, sizeof path, "%s/fm1-wifi.txt", L.dir);
    if ((f = fopen(path, "r"))) {
        if (fscanf(f, "%39s %d", L.last_ip, &L.last_port) != 2)
            L.last_ip[0] = 0;
        fclose(f);
    }
}
static void remember_save(void)
{
    char path[460];
    FILE *f;
    snprintf(L.last_ip, sizeof L.last_ip, "%s", L.ip);
    L.last_port = L.port;
    if (!L.dir[0])
        return;
    snprintf(path, sizeof path, "%s/fm1-wifi.txt", L.dir);
    if ((f = fopen(path, "w"))) {
        fprintf(f, "%s %d\n", L.ip, L.port);
        fclose(f);
    }
}

void fm1link_init(const char *data_dir, uint16_t udp_port)
{
    snprintf(L.dir, sizeof L.dir, "%s", data_dir ? data_dir : "");
    L.udp_port = udp_port ? udp_port : RFM_UDP_PORT;
    remember_load();
}

/* ------------------------------------------------------------------ out */
static int up(void) { return L.tcp >= 0 || L.pgen; }
static int flush(void)
{
    if (L.pgen) {                                       /* a page's FM-1: as much as the pipe takes now, the rest later */
        const int k = L.out_n ? fm1pipe_write(L.pgen, L.out, (int)L.out_n) : 0;
        if (k < 0)
            return 0;
        memmove(L.out, L.out + k, L.out_n - (size_t)k);
        L.out_n -= (size_t)k;
        return 1;
    }
    while (L.out_n) {
        const ssize_t k = send(L.tcp, L.out, L.out_n, 0);
        if (k > 0) {
            memmove(L.out, L.out + k, L.out_n - (size_t)k);
            L.out_n -= (size_t)k;
        } else if (k < 0 && (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR))
            return 1;
        else
            return 0;
    }
    return 1;
}
static int send_msg(uint8_t cmd, const uint8_t *body, size_t n)
{
    const size_t k = rfm_frame(L.out + L.out_n, sizeof L.out - L.out_n, cmd, L.seq, body, n);
    if (!k)
        return 0;                                       /* no room: the link is stalled past anything we keep */
    L.seq++, L.out_n += k;
    return flush();
}
static void emit_tiles(void *ctx, const uint8_t *body, size_t n)
{
    (void)ctx;
    send_msg(RFM_TILES, body, n);
    L.st.frame_bytes += (uint32_t)n;
}

/* ------------------------------------------------------------------ the states */
static void close_tcp(void)
{
    if (L.tcp >= 0)
        close(L.tcp);
    L.tcp = -1, L.out_n = 0, L.in_flight = 0, L.hello_ok = 0;
    L.pgen = 0, L.ble = 0, L.ble_fast = 0, L.hold = 0, L.scr.hold = 0, L.snapping = 0;
    rfm_reader_init(&L.rd);
}
static void drop(const char *why, uint32_t avoid_ms)
{
    char m[120];
    snprintf(m, sizeof m, "dropped %s (%s)", L.ip, why);
    note(m);
    if (L.state == FM1L_LINKED) {
        fd_fm1_linked(0);                               /* every key and button let go, "FM-1 lost" said */
        L.st.drops++;
    }
    if (L.pgen)                                         /* a page's FM-1 that failed: tried again in 4 s, or when another page offers one */
        L.pavoid = L.pgen, L.pavoid_until = L.now + AVOID_LAST_MS;
    else {
        snprintf(L.avoid_ip, sizeof L.avoid_ip, "%s", L.ip);
        L.avoid_until = L.now + avoid_ms;
    }
    close_tcp();
    L.state = FM1L_SEARCHING;
    L.t_search = L.now - SEARCH_MS;                     /* search again at once */
    L.nev = 0;
}
static void go_off(void)
{
    if (up() && L.state == FM1L_LINKED) {
        uint8_t b[3];
        send_msg(RFM_SESSION, b, rfm_body_session(b, 0, 0));      /* the session ended: the FM-1 back to its own screens */
        fd_fm1_linked(0);
    }
    close_tcp();
    if (L.udp >= 0)
        close(L.udp);
    L.udp = -1, L.state = FM1L_OFF;
}
void fm1link_stop(void) { go_off(); }

/* an FM-1 a page offers (fm1pipe.h): linked through it at once, ahead of any on Wi-Fi. 1 if it is being linked */
static int page_fm1(void)
{
    char name[32];
    int tr = 0;
    const uint32_t g = fm1pipe_offered(name, sizeof name, &tr);
    if (!g || (g == L.pavoid && (int32_t)(L.pavoid_until - L.now) > 0))
        return 0;
    close_tcp();
    L.pgen = g;
    snprintf(L.ip, sizeof L.ip, "%s", tr == FM1P_BLE ? "Bluetooth, page" : "USB, page");
    snprintf(L.name, sizeof L.name, "%s", name);
    {
        char m[100];
        snprintf(m, sizeof m, "linking to %s through the page's computer (%s)", L.name, tr == FM1P_BLE ? "Bluetooth MIDI" : "USB MIDI");
        note(m);
    }
    L.state = FM1L_LINKING, L.t_conn = L.now, L.seq = 0;
    rfm_reader_init(&L.rd);
    return 1;
}

static void search(void)
{
    struct sockaddr_in a;
    if (page_fm1())
        return;
    if (L.udp < 0) {
        const int on = 1;
        L.udp = socket(AF_INET, SOCK_DGRAM, 0);
        if (L.udp < 0)
            return;
        setsockopt(L.udp, SOL_SOCKET, SO_BROADCAST, &on, sizeof on);
        nonblock(L.udp);
    }
    if (L.now - L.t_search >= SEARCH_MS) {
        L.t_search = L.now;
        memset(&a, 0, sizeof a);
        a.sin_family = AF_INET, a.sin_port = htons(L.udp_port);
        if (L.last_ip[0] && inet_pton(AF_INET, L.last_ip, &a.sin_addr) == 1)        /* the one last linked, first */
            sendto(L.udp, RFM_DISCOVER, 5, 0, (struct sockaddr *)&a, sizeof a);
        a.sin_addr.s_addr = htonl(INADDR_BROADCAST);
        sendto(L.udp, RFM_DISCOVER, 5, 0, (struct sockaddr *)&a, sizeof a);
    }
    for (;;) {
        char buf[512];
        struct sockaddr_in from;
        socklen_t fl = sizeof from;
        const ssize_t k = recvfrom(L.udp, buf, sizeof buf - 1, 0, (struct sockaddr *)&from, &fl);
        rfm_found_t f;
        if (k <= 0)
            break;
        buf[k] = 0;
        if (!rfm_parse_discovery(buf, (size_t)k, &f))
            continue;
        L.st.answers++;
        if (!f.ip[0] || !strcmp(f.ip, "0.0.0.0"))
            inet_ntop(AF_INET, &from.sin_addr, f.ip, sizeof f.ip);
        if (f.busy)
            continue;                                   /* another tool holds it: left to it (decision 2) */
        if (!strcmp(f.ip, L.avoid_ip) && (int32_t)(L.avoid_until - L.now) > 0)
            continue;
        snprintf(L.ip, sizeof L.ip, "%s", f.ip);
        snprintf(L.name, sizeof L.name, "%s", f.name);
        L.port = f.port > 0 ? f.port : RFM_TCP_PORT;
        memset(&a, 0, sizeof a);
        a.sin_family = AF_INET, a.sin_port = htons((uint16_t)L.port);
        if (inet_pton(AF_INET, L.ip, &a.sin_addr) != 1)
            continue;
        L.tcp = socket(AF_INET, SOCK_STREAM, 0);
        if (L.tcp < 0)
            return;
        nonblock(L.tcp);
        {
            const int one = 1;
            setsockopt(L.tcp, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one);
        }
        if (connect(L.tcp, (struct sockaddr *)&a, sizeof a) < 0 && errno != EINPROGRESS) {
            close_tcp();
            continue;
        }
        {
            char m[100];
            snprintf(m, sizeof m, "linking to %s (%s) port %d", L.ip, L.name, L.port);
            note(m);
        }
        L.state = FM1L_LINKING, L.t_conn = L.now, L.seq = 0;
        rfm_reader_init(&L.rd);
        return;
    }
}

static void got(uint8_t cmd, const uint8_t *b, size_t n)
{
    switch (cmd) {
    case RFM_HELLO_R: {
        rfm_hello_t h;
        uint8_t s[3];
        if (!rfm_parse_hello(b, n, &h) || (!L.pgen && !(h.caps & RFM_CAP_PANEL_EV))) {
            drop(L.pgen ? "not RemoteFM1" : "not RemoteFM1's Wi-Fi build", AVOID_MS);
            return;
        }
        L.body_max = h.body_max && h.body_max < RFM_BODY_MAX_TCP ? h.body_max : RFM_BODY_MAX_TCP;
        L.max_flight = h.max_in_flight >= 2 ? 2 : 1;    /* two frames in flight when it takes them: one decodes while the next travels */
        if (L.pgen) {                                   /* a page's FM-1 speaks SysEx: its bodies are SysEx's, and Bluetooth is slow */
            L.body_max = h.sx_max && h.sx_max < 1024 ? h.sx_max : 1024;
            L.ble = (h.transports & 0x10) && h.sxq <= 256;
            if (L.ble)
                L.max_flight = 1;
            L.hold = L.ble && (h.caps & RFM_CAP_HOLD);
            L.ble_fast = L.ble && (h.caps & (1u << 8));
        }
        L.hello_ok = 1;
        send_msg(RFM_SESSION, s, rfm_body_session(s, 1, KEEPALIVE));
        break;
    }
    case RFM_ACK:
        if (L.state == FM1L_LINKING && L.hello_ok) {
            uint8_t t[1];
            send_msg(RFM_TOUCH, t, rfm_body_touch(t, 1, 1));          /* the keys' velocity and pressure */
            L.state = FM1L_LINKED, L.t_panel = L.now, L.in_flight = 0, L.leds_ever = 0, L.master_hi = -1, L.t_stats = L.now;
            rfm_screen_reset(&L.scr);
            L.scr.hold = (uint8_t)L.hold, L.snapping = 0;
            L.st.links++;
            if (!L.pgen)
                remember_save();
            note("linked");
            fd_fm1_linked(1);
        }
        break;
    case RFM_PANEL_R: {
        rfm_panel_t p;
        if (rfm_parse_panel(b, n, &p)) {
            L.t_panel = L.now;
            if (L.state == FM1L_LINKED && !(p.flags & 1))
                drop("its session ended", AVOID_LAST_MS);
        }
        break;
    }
    case RFM_FRAME_ACK: {
        rfm_frame_ack_t a;
        if (rfm_parse_frame_ack(b, n, &a)) {
            if (L.in_flight > 0) {
                const uint32_t rtt = L.now - L.t_sent[0];
                L.rtt_sum += rtt, L.rtt_n++, L.rtt_max = rtt > L.rtt_max ? rtt : L.rtt_max;
                memmove(L.t_sent, L.t_sent + 1, sizeof L.t_sent - sizeof L.t_sent[0]);
                L.in_flight--;
            }
            L.t_ack = L.now;
            if (a.status & RFM_ACK_RESET)
                rfm_screen_reset(&L.scr), L.snapping = 0;     /* its screen is black again: everything sent anew */
        }
        break;
    }
    case RFM_PANEL_EV: {
        rfm_ev_t e[48];
        const int k = rfm_parse_events(b, n, e, 48, &L.master_hi);
        for (int i = 0; i < k && L.nev < (int)(sizeof L.evq / sizeof L.evq[0]); i++) {
            fm1_ev *o = &L.evq[L.nev++];
            o->kind = e[i].kind == RFM_EV_KEY ? FM1_EV_KEY : e[i].kind == RFM_EV_KEY_PRESSURE ? FM1_EV_PRESSURE
                    : e[i].kind == RFM_EV_BUTTON ? FM1_EV_BUTTON : e[i].kind == RFM_EV_ENCODER ? FM1_EV_ENCODER : FM1_EV_MASTER;
            o->id = e[i].id, o->down = e[i].down, o->value = e[i].value;
        }
        L.st.events += (uint32_t)k;
        break;
    }
    case RFM_MIDI_IN:
        fd_fm1_midi_in(b, (int)n);                      /* its MIDI jack: an input of Fever Dream's, "FM-1 MIDI IN" */
        break;
    default: break;
    }
}

static void read_tcp(void)
{
    for (;;) {
        uint8_t buf[4096];
        if (L.pgen) {
            const int g = fm1pipe_read(L.pgen, buf, (int)sizeof buf);
            if (g < 0)
                drop("the page let it go", AVOID_LAST_MS);
            if (g <= 0)
                return;
            size_t at = 0;
            while (at < (size_t)g) {
                at += rfm_reader_feed(&L.rd, buf + at, (size_t)g - at);
                uint8_t cmd;
                const uint8_t *b;
                size_t n;
                while (up() && rfm_reader_next(&L.rd, &cmd, &b, &n))
                    got(cmd, b, n);
                if (!up())
                    return;
            }
            continue;
        }
        const ssize_t k = recv(L.tcp, buf, sizeof buf, 0);
        if (k == 0) {
            drop("the connection ended", AVOID_LAST_MS);
            return;
        }
        if (k < 0) {
            if (errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR)
                drop(strerror(errno), AVOID_LAST_MS);
            return;
        }
        size_t at = 0;
        while (at < (size_t)k) {
            at += rfm_reader_feed(&L.rd, buf + at, (size_t)k - at);
            uint8_t cmd;
            const uint8_t *b;
            size_t n;
            while (up() && rfm_reader_next(&L.rd, &cmd, &b, &n))
                got(cmd, b, n);
            if (!up())
                return;
        }
    }
}

static void linking(void)
{
    struct pollfd p = {L.tcp, POLLOUT, 0};
    if (L.pgen && L.seq == 0) {                         /* a page's FM-1: there already */
        uint8_t b[16];
        send_msg(RFM_HELLO, b, rfm_body_hello(b, "FEVER DREAM"));
    } else if (!L.hello_ok && L.seq == 0) {                    /* the connection under way: HELLO once it is made */
        if (poll(&p, 1, 0) == 1 && (p.revents & (POLLOUT | POLLERR | POLLHUP))) {
            int err = 0;
            socklen_t el = sizeof err;
            getsockopt(L.tcp, SOL_SOCKET, SO_ERROR, &err, &el);
            if (err) {
                drop(strerror(err), AVOID_MS);
                return;
            }
            uint8_t b[16];
            send_msg(RFM_HELLO, b, rfm_body_hello(b, "FEVER DREAM"));
        } else if (L.now - L.t_conn > CONNECT_MS) {
            drop("no connection", AVOID_MS);
            return;
        }
    }
    if (up() && L.seq)
        read_tcp();
    if (up() && L.state == FM1L_LINKING && L.now - L.t_conn > LINK_MS)
        drop("no session", AVOID_MS);
}

static void linked(void)
{
    if (!L.pgen && fm1pipe_offered(0, 0, 0)) {         /* a page offers its FM-1: it is nearer than one on Wi-Fi */
        drop("an FM-1 on the page's computer is taken instead", AVOID_LAST_MS);
        return;
    }
    read_tcp();
    if (!up())
        return;
    if (!flush()) {
        drop("the connection failed", AVOID_LAST_MS);
        return;
    }
    if (L.now - L.t_panel > PANEL_MS) {
        drop("no word from it for 6 s", AVOID_LAST_MS);
        return;
    }
    if (L.in_flight && L.now - L.t_sent[0] > ACK_MS) {
        drop("a frame not acknowledged for 5 s", AVOID_LAST_MS);
        return;
    }
    const int draw = L.in_flight < (L.max_flight ? L.max_flight : 1) && L.now - L.t_frame >= (L.ble ? BLE_FRAME_MS : FRAME_MS);
    const int lights = L.now - L.t_leds >= (L.ble ? BLE_LEDS_MS : LEDS_MIN_MS);
    if (L.nev || draw || lights) {
        struct timespec a, b;
        uint16_t *into = draw && !L.snapping ? L.want : 0;
        clock_gettime(CLOCK_MONOTONIC, &a);
        fd_fm1(L.evq, L.nev, into, L.leds, &L.green, L.now);
        clock_gettime(CLOCK_MONOTONIC, &b);
        if (into) {
            const uint32_t us = (uint32_t)((b.tv_sec - a.tv_sec) * 1000000 + (b.tv_nsec - a.tv_nsec) / 1000);
            L.draw_us += us, L.draw_n++, L.draw_max = us > L.draw_max ? us : L.draw_max;
        }
        L.nev = 0;
    }
    if (draw) {
        L.t_frame = L.now;
        if (L.ble && !L.snapping)
            memcpy(L.snap, L.want, sizeof L.snap);      /* Bluetooth: this screen latched until all of it has gone */
        const size_t n = rfm_screen_frame(&L.scr, L.ble ? L.snap : L.want, (size_t)L.body_max,
                                          L.ble ? (L.ble_fast ? BLE_TILES_FAST : BLE_TILES) : RFM_FRAME_TILES_MAX, emit_tiles, 0);
        L.snapping = L.ble && n && L.scr.cut;
        if (n) {
            L.t_sent[L.in_flight++] = L.now;
            L.st.frames++, L.n_ev_frame++;
        } else
            L.n_same++;
    }
    if (lights && (!L.leds_ever || memcmp(L.leds, L.leds_sent, sizeof L.leds) || L.green != L.green_sent || L.now - L.t_leds >= LEDS_MS)) {
        uint8_t b[45];
        send_msg(RFM_LEDS, b, rfm_body_leds(b, L.leds, L.green));           /* (also the keepalive: at least once a second) */
        memcpy(L.leds_sent, L.leds, sizeof L.leds), L.green_sent = L.green, L.t_leds = L.now, L.leds_ever = 1;
    }
    if (L.now - L.t_stats >= STATS_MS) {
        if (L.rtt_n) {
            char m[220];
            snprintf(m, sizeof m, "frames %u in %u s, acknowledged in %u ms on average, %u ms at most (%d in flight); drawn in %.1f ms, %.1f at most; polls %u ms apart at most, %u draws unchanged",
                     (unsigned)L.n_ev_frame, (unsigned)((L.now - L.t_stats) / 1000), (unsigned)(L.rtt_sum / L.rtt_n), (unsigned)L.rtt_max, L.max_flight,
                     L.draw_n ? L.draw_us / 1000.0 / L.draw_n : 0.0, L.draw_max / 1000.0, (unsigned)L.gap_max, (unsigned)L.n_same);
            note(m);
        }
        L.t_stats = L.now, L.rtt_sum = L.rtt_max = L.rtt_n = L.n_ev_frame = 0, L.gap_max = L.n_same = 0, L.draw_us = L.draw_max = L.draw_n = 0;
    }
}

void fm1link_poll(uint32_t now_ms)
{
    if (L.t_poll && now_ms - L.t_poll > L.gap_max)
        L.gap_max = now_ms - L.t_poll;
    L.t_poll = now_ms;
    L.now = now_ms;
    fd_fm1_link = L.state;                              /* (for the page: core.h) */
    if (!fd_fm1_wanted()) {                             /* Setup's FM-1 row Off: nothing open */
        if (L.state != FM1L_OFF)
            go_off();
        return;
    }
    if (L.state == FM1L_OFF) {
        L.state = FM1L_SEARCHING;
        L.t_search = now_ms - SEARCH_MS;
    }
    switch (L.state) {
    case FM1L_SEARCHING: search(); break;
    case FM1L_LINKING: linking(); break;
    case FM1L_LINKED: linked(); break;
    default: break;
    }
}

void fm1link_status_get(fm1link_status *s)
{
    *s = L.st;
    s->state = L.state;
    snprintf(s->addr, sizeof s->addr, "%s", L.state == FM1L_OFF || L.state == FM1L_SEARCHING ? "" : L.ip);
    snprintf(s->name, sizeof s->name, "%s", L.state == FM1L_LINKED ? L.name : "");
}
const char *fm1link_state_name(int s)
{
    return s == FM1L_SEARCHING ? "searching" : s == FM1L_LINKING ? "connecting" : s == FM1L_LINKED ? "connected" : "off";
}
