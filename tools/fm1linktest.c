/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* The FM-1 link (plat/fm1/fm1link.c) against a stand-in FM-1 on this computer: found by its UDP answer, linked over
 * TCP, the screen decoded on the stand-in's side, its panel's events played, a dropped connection recovered from,
 * and nothing held open with Setup's FM-1 row Off. The stand-in speaks RemoteFM1's protocol 2 as docs/PROTOCOL.md
 * section 10 has it (written from the document, as the link is). */
#include <arpa/inet.h>
#include <errno.h>
#include <netinet/in.h>
#include <poll.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include "../plat/fm1/fm1link.h"
#include "../plat/fm1/fm1pipe.h"
#include "../plat/fm1/rfm_wire.h"
#include "cmd.h"
#include "core.h"
#include "ctl.h"
#include "fd.h"
#include "fm1.h"

static int failed;
static void ok(const char *name, int pass)
{
    printf("%s %s\n", pass ? "ok  " : "FAIL", name);
    failed += !pass;
}
static uint32_t ms(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint32_t)(t.tv_sec * 1000 + t.tv_nsec / 1000000);
}

/* ------------------------------------------------------------------ the stand-in FM-1 */
#define UDP_PORT 27741
static struct {
    pthread_mutex_t mu;
    int udp, lis, con, tcp_port, stop, drop_now, busy;
    uint32_t seq;
    rfm_reader_t rd;
    uint16_t screen[RFM_W * RFM_H];
    uint8_t leds[45];
    int session, keepalive, touch, frames, hellos, sessions_ended, accepts;
    char host[20];
    uint8_t evq[256];
    int nev;
} U = {.mu = PTHREAD_MUTEX_INITIALIZER, .udp = -1, .lis = -1, .con = -1};

static void u_send(uint8_t cmd, const uint8_t *b, size_t n)
{
    uint8_t m[RFM_HDR + 512];
    const size_t k = rfm_frame(m, sizeof m, cmd, U.seq++, b, n);
    if (U.con >= 0 && k)
        send(U.con, m, k, 0);
}
static void u_got(uint8_t cmd, const uint8_t *b, size_t n)
{
    switch (cmd) {
    case RFM_HELLO: {
        uint8_t h[67] = {0};
        memcpy(h, "RemoteFM1", 9), h[16] = 2, memcpy(h + 17, "0.4.1", 5);
        h[41] = 0x00, h[42] = 0x10, memcpy(h + 43, "FM-1_729", 8);
        h[51] = 240, h[53] = 240, h[55] = 0x2C, h[56] = 0x76, h[57] = 2;
        snprintf(U.host, sizeof U.host, "%.*s", (int)n, (const char *)b);
        U.hellos++;
        u_send(RFM_HELLO_R, h, sizeof h);
        break;
    }
    case RFM_SESSION:
        if (n >= 3 && b[0]) {
            U.session = 1, U.keepalive = b[1] | b[2] << 8;
            memset(U.screen, 0, sizeof U.screen);      /* a session start: its screen black */
            u_send(RFM_ACK, 0, 0);
        } else if (n >= 1) {
            U.session = 0, U.sessions_ended++;
            u_send(RFM_ACK, 0, 0);
        }
        break;
    case RFM_TOUCH: U.touch = n ? b[0] : 0; break;
    case RFM_LEDS: if (n == 45) memcpy(U.leds, b, 45); break;
    case RFM_TILES: {
        if (rfm_tiles_apply(U.screen, b, n) != 0)
            printf("stand-in: a malformed TILES body\n");
        if (n >= 3 && (b[2] & 1)) {                     /* END: acknowledged */
            uint8_t a[12] = {b[0], b[1], 0};
            U.frames++;
            u_send(RFM_FRAME_ACK, a, 12);
        }
        break;
    }
    default: break;
    }
}
static void *unit_main(void *arg)
{
    (void)arg;
    uint32_t t_panel = 0;
    while (!U.stop) {
        struct pollfd p[3] = {{U.udp, POLLIN, 0}, {U.lis, POLLIN, 0}, {U.con, POLLIN, 0}};
        poll(p, U.con >= 0 ? 3 : 2, 5);
        pthread_mutex_lock(&U.mu);
        if (p[0].revents & POLLIN) {                    /* discovery */
            char buf[64], ans[256];
            struct sockaddr_in from;
            socklen_t fl = sizeof from;
            const ssize_t k = recvfrom(U.udp, buf, sizeof buf, 0, (struct sockaddr *)&from, &fl);
            if (k >= 5 && !memcmp(buf, "RFM1?", 5)) {
                const int n = snprintf(ans, sizeof ans, "RFM1!\nname=FM-1 TEST\nid=FM-1_72900\nver=0.4.1\nport=%d\nip=127.0.0.1\nbusy=%d\nsession=%d\n",
                                       U.tcp_port, U.busy || U.con >= 0, U.session);
                sendto(U.udp, ans, (size_t)n, 0, (struct sockaddr *)&from, fl);
            }
        }
        if ((p[1].revents & POLLIN)) {
            const int c = accept(U.lis, 0, 0);
            if (c >= 0) {
                if (U.con >= 0)
                    close(U.con);                       /* a new host replaces the one before */
                U.con = c, U.seq = 0, U.accepts++;
                rfm_reader_init(&U.rd);
            }
        }
        if (U.con >= 0 && (p[2].revents & (POLLIN | POLLHUP))) {
            uint8_t buf[8192];
            const ssize_t k = recv(U.con, buf, sizeof buf, 0);
            if (k <= 0) {
                close(U.con), U.con = -1, U.session = 0;
            } else {
                size_t at = 0;
                while (at < (size_t)k) {
                    at += rfm_reader_feed(&U.rd, buf + at, (size_t)k - at);
                    uint8_t cmd;
                    const uint8_t *b;
                    size_t n;
                    while (rfm_reader_next(&U.rd, &cmd, &b, &n))
                        u_got(cmd, b, n);
                }
            }
        }
        if (U.con >= 0 && U.session) {
            if (ms() - t_panel >= 1000) {               /* PANEL_R, the heartbeat */
                uint8_t pr[25] = {0};
                pr[24] = 1;
                t_panel = ms();
                u_send(RFM_PANEL_R, pr, 25);
            }
            if (U.nev) {
                u_send(RFM_PANEL_EV, U.evq, (size_t)U.nev);
                U.nev = 0;
            }
        }
        if (U.drop_now && U.con >= 0) {                 /* Wi-Fi gone: the connection ends */
            close(U.con), U.con = -1, U.session = 0, U.drop_now = 0;
        }
        pthread_mutex_unlock(&U.mu);
    }
    return 0;
}
static void unit_ev(const uint8_t *b, int n)
{
    pthread_mutex_lock(&U.mu);
    memcpy(U.evq + U.nev, b, (size_t)n), U.nev += n;
    pthread_mutex_unlock(&U.mu);
}

/* ------------------------------------------------------------------ an FM-1 on a page's computer (fm1pipe.h) */
/* The page's side, as web/js/fm1relay.js does it, with the unit behind it: the link's bytes taken from the pipe as the
 * server would send them (message 140), the unit's answers put back as the page would (message 11). A USB unit, or a
 * Bluetooth one (HELLO_R: transports bit4, 128 packets free; HOLD in caps) */
#define PAGE_CL 3
static struct {
    int on, ble, session, frames, hellos, max_body, max_frame, held, shown, in_flight, max_in_flight, cur_frame, gone;
    uint32_t seq, t_panel;
    rfm_reader_t rd;
    uint16_t screen[RFM_W * RFM_H];
    uint8_t evq[64];
    int nev;
} G;
static void pg_send(uint8_t cmd, const uint8_t *b, size_t n)
{
    uint8_t m[1 + RFM_HDR + 512];
    m[0] = 2;
    const size_t k = rfm_frame(m + 1, sizeof m - 1, cmd, G.seq++, b, n);
    if (k)
        fm1pipe_page_in(PAGE_CL, m, (int)k + 1);
}
static void pg_offer(const char *name)
{
    uint8_t m[40];
    const int n = (int)strlen(name);
    m[0] = 1, m[1] = (uint8_t)G.ble, memcpy(m + 2, name, (size_t)n);
    fm1pipe_page_in(PAGE_CL, m, n + 2);
}
static void pg_got(uint8_t cmd, const uint8_t *b, size_t n)
{
    switch (cmd) {
    case RFM_HELLO: {
        uint8_t h[67] = {0};
        memcpy(h, "RemoteFM1", 9), h[16] = 2, memcpy(h + 17, "0.3.6", 5);
        h[25] = G.ble ? 0x31 : 0x05;                    /* USB configured; Bluetooth connected and its SysEx heard */
        h[29] = G.ble ? 128 : 0xC0, h[30] = G.ble ? 0 : 3;              /* sxq: 128 over Bluetooth, 960 over USB */
        h[39] = 0x00, h[40] = 0x04, h[41] = 0x00, h[42] = 0x40;          /* SysEx 1024, bulk 16384 */
        memcpy(h + 43, "FM-1_720", 8);
        h[51] = 240, h[53] = 240, h[55] = 0xAF, h[56] = 0x0E, h[57] = 2;  /* no PANEL_EV: the USB build */
        G.hellos++;
        pg_send(RFM_HELLO_R, h, sizeof h);
        break;
    }
    case RFM_SESSION:
        if (n >= 3 && b[0]) {
            G.session = 1, G.in_flight = 0;
            memset(G.screen, 0, sizeof G.screen);
            pg_send(RFM_ACK, 0, 0);
        } else if (n >= 1) {
            G.session = 0;
            pg_send(RFM_ACK, 0, 0);
        }
        break;
    case RFM_TILES:
        if (rfm_tiles_apply(G.screen, b, n) != 0)
            printf("page's unit: a malformed TILES body\n");
        if ((int)n > G.max_body)
            G.max_body = (int)n;
        G.cur_frame += (int)n;
        if (n >= 3 && (b[2] & 1)) {
            uint8_t a[12] = {b[0], b[1], 0};
            if (G.cur_frame > G.max_frame)
                G.max_frame = G.cur_frame;
            G.cur_frame = 0, G.frames++, G.held += (b[2] & 2) != 0, G.shown += !(b[2] & 2);
            pg_send(RFM_FRAME_ACK, a, 12);
        }
        break;
    default: break;
    }
}
static void pg_step(void)
{
    uint8_t buf[16384];
    int cl, k;
    if (!G.on)
        return;
    while ((k = fm1pipe_page_out(&cl, buf, (int)sizeof buf)) > 0) {
        size_t at = 0;
        while (at < (size_t)k) {
            at += rfm_reader_feed(&G.rd, buf + at, (size_t)k - at);
            uint8_t cmd;
            const uint8_t *b;
            size_t n;
            while (rfm_reader_next(&G.rd, &cmd, &b, &n))
                pg_got(cmd, b, n);
        }
    }
    if (G.session && ms() - G.t_panel >= 500) {
        uint8_t pr[25] = {0};
        pr[24] = 1, G.t_panel = ms();
        pg_send(RFM_PANEL_R, pr, 25);
        pg_offer(G.ble ? "FM-1 7938" : "FM-1");          /* (the page says so every two seconds) */
    }
    if (G.nev) {
        pg_send(RFM_PANEL_EV, G.evq, (size_t)G.nev);    /* the panel's plain MIDI, put in PANEL_EV by the page */
        G.nev = 0;
    }
}

/* ------------------------------------------------------------------ the host */
static fm1link_status S;
static void run(uint32_t for_ms)                /* the control thread's loop, as plat/move runs it */
{
    const uint32_t end = ms() + for_ms;
    while ((int32_t)(end - ms()) > 0) {
        const uint32_t t = ms();
        fd_ui_step(t);
        fm1link_poll(t);
        pg_step();
        usleep(2000);
    }
    fm1link_status_get(&S);
}
static int said(const char *what)
{
    char w[512];
    int hit = 0;
    while (fd_say_take(w, sizeof w))
        if (strstr(w, what))
            hit = 1;
    return hit;
}
#define RGB(h) FM1_RGB(h)               /* a page colour as the FM-1 shows it (fm1.h) */

int main(void)
{
    struct sockaddr_in a;
    socklen_t al = sizeof a;
    const int one = 1;
    char dir[64] = "build/fm1link-XXXXXX", path[120];
    mkdir("build", 0755);
    if (!mkdtemp(dir))
        return 1;
    /* the stand-in's sockets */
    U.udp = socket(AF_INET, SOCK_DGRAM, 0);
    setsockopt(U.udp, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
    memset(&a, 0, sizeof a);
    a.sin_family = AF_INET, a.sin_port = htons(UDP_PORT), a.sin_addr.s_addr = htonl(INADDR_ANY);
    if (bind(U.udp, (struct sockaddr *)&a, sizeof a) != 0) {
        printf("FAIL no UDP port %d here\n", UDP_PORT);
        return 1;
    }
    U.lis = socket(AF_INET, SOCK_STREAM, 0);
    setsockopt(U.lis, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
    a.sin_port = 0, a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    bind(U.lis, (struct sockaddr *)&a, sizeof a);
    listen(U.lis, 2);
    getsockname(U.lis, (struct sockaddr *)&a, &al);
    U.tcp_port = ntohs(a.sin_port);
    pthread_t th;
    pthread_create(&th, 0, unit_main, 0);
    /* the address remembered: the search asks it first (a broadcast need not come back to this computer) */
    snprintf(path, sizeof path, "%s/fm1-wifi.txt", dir);
    FILE *f = fopen(path, "w");
    fprintf(f, "127.0.0.1 %d\n", U.tcp_port);
    fclose(f);

    fd_init(0);
    fd_test_speech(1);
    fm1link_init(dir, UDP_PORT);
    run(300);
    said("");
    ok("FM-1 row Off: nothing opened", S.state == FM1L_OFF && U.accepts == 0);

    fd_test_cmd(FC_HOST_SET, -1, -1, 4, 1);              /* Setup: FM-1 On */
    run(2500);
    ok("found and linked", S.state == FM1L_LINKED && S.links == 1);
    ok("HELLO names Fever Dream", !strcmp(U.host, "FEVER DREAM"));
    ok("SESSION with a keepalive of 10 s", U.session && U.keepalive == 10000);
    ok("TOUCH asks velocity and pressure", U.touch == 3);
    ok("said: FM-1 connected", said("FM-1 connected"));
    ok("the screen sent: the stand-in shows track 1's colour top left", U.screen[2 * 240 + 4] == RGB(0xf07a28) && U.frames >= 1);
    {
        int c;
        uint8_t bit;
        rfm_led_place(RFM_B_HOME, &c, &bit);
        ok("the lights sent: HOME lit (TRACK)", (U.leds[c] & bit) != 0);
    }

    /* its panel plays Fever Dream: EDIT opens MIX */
    {
        const uint8_t ev[] = {0x9E, RFM_B_EDIT, 127, 0x8E, RFM_B_EDIT, 0};
        unit_ev(ev, sizeof ev);
        run(400);
        ok("EDIT on the FM-1: MIX", fm1_view() == FM1_V_MIX && S.events >= 2);
        ok("the stand-in's screen says MIX (the panel's green rim)", U.screen[(2 * 13) * 240 + 2 * 60] == RGB(0x4bd26b));
    }
    /* K1 lowers the chosen track's level */
    {
        const float lv = P.t[C.trk].level;
        const uint8_t ev[] = {0xBE, 16 + RFM_E_K1, 64 - 10};
        unit_ev(ev, sizeof ev);
        run(300);
        ok("K1 on the FM-1: the level down", P.t[C.trk].level < lv);
    }

    /* the Wi-Fi drops with a step key held */
    {
        const uint8_t back[] = {0x9E, RFM_B_HOME, 127, 0x8E, RFM_B_HOME, 0, 0x9F, 53 + 4, 100};
        unit_ev(back, sizeof back);
        run(500);
        ok("a step held from the FM-1", c_held_steps(0) == 1);
        pthread_mutex_lock(&U.mu);
        U.drop_now = 1;
        pthread_mutex_unlock(&U.mu);
        run(300);
        ok("dropped: searching again", S.state != FM1L_LINKED && S.drops == 1);
        ok("dropped: the step let go", c_held_steps(0) == 0);
        ok("dropped: said FM-1 lost", said("FM-1 lost"));
        run(7000);
        ok("back: linked again", S.state == FM1L_LINKED && S.links == 2);
        ok("back: the whole screen sent again", U.screen[2 * 240 + 4] != 0);
    }

    /* an FM-1 on the page's computer, over USB: taken ahead of the one on Wi-Fi */
    {
        G.on = 1;
        rfm_reader_init(&G.rd);
        pg_offer("FM-1");
        run(1500);
        ok("page's FM-1: the Wi-Fi one let go, this one linked", S.state == FM1L_LINKED && !strcmp(S.name, "FM-1") && !strcmp(S.addr, "USB, page"));
        ok("page's FM-1: HELLO and a session", G.hellos == 1 && G.session);
        ok("page's FM-1: the screen sent", G.screen[2 * 240 + 4] != 0 && G.frames >= 1);
        ok("page's FM-1: TILES bodies within SysEx's 1024 bytes", G.max_body > 0 && G.max_body <= 1024);
        const uint8_t ev[] = {0x9E, RFM_B_EDIT, 127, 0x8E, RFM_B_EDIT, 0};
        const int v0 = fm1_view();
        memcpy(G.evq, ev, sizeof ev), G.nev = sizeof ev;
        run(400);
        ok("page's FM-1: EDIT plays Fever Dream", fm1_view() != v0);
        ok("Wi-Fi's stand-in: its session ended", !U.session);
        /* the page lets it go: searching again, Wi-Fi's found */
        const uint8_t none[] = {0};
        fm1pipe_page_in(PAGE_CL, none, 1);
        G.on = 0, G.session = 0;
        run(300);
        ok("page's FM-1 withdrawn: dropped", S.state != FM1L_LINKED || strcmp(S.addr, "USB, page"));
        run(7000);
        ok("then the Wi-Fi one again", S.state == FM1L_LINKED && strcmp(S.addr, "USB, page"));
    }
    /* over Bluetooth MIDI: one frame in flight, small frames, a big change held and shown whole */
    {
        memset(&G, 0, sizeof G);
        G.on = 1, G.ble = 1;
        rfm_reader_init(&G.rd);
        pg_offer("FM-1 7938");
        run(4000);
        ok("Bluetooth: linked", S.state == FM1L_LINKED && !strcmp(S.addr, "Bluetooth, page"));
        ok("Bluetooth: frames of at most 1,500 bytes of tiles (+ headers)", G.max_frame > 0 && G.max_frame <= 1500 + 3 * 40);
        ok("Bluetooth: the first screen sent in held frames", G.held >= 1);
        ok("Bluetooth: the whole screen there in the end", G.screen[2 * 240 + 4] != 0);
        {   /* a screen that keeps changing (a knob turning on and on): whole screens still shown, not held for ever */
            const int s0 = G.shown;
            for (int i = 0; i < 30; i++) {
                const uint8_t ev[] = {0xBE, 16 + RFM_E_K1, i & 1 ? 63 : 65};
                memcpy(G.evq, ev, 3), G.nev = 3;
                run(100);
            }
            ok("Bluetooth: changing all the time, a whole screen shown again and again", G.shown - s0 >= 8);
        }
        fm1pipe_page_in(PAGE_CL, 0, -1);                /* the page closed */
        G.on = 0;
        run(300);
        ok("the page closed: its FM-1 dropped", strcmp(S.addr, "Bluetooth, page"));
        run(7000);
        ok("and the Wi-Fi one linked again", S.state == FM1L_LINKED);
    }

    /* the pipe full (the link not reading): a message that does not fit is refused whole, never stored in part */
    {
        memset(&G, 0, sizeof G);
        pg_offer("FM-1");                               /* (no run(): the link does not read meanwhile) */
        const uint32_t r0 = fm1pipe_refused();
        uint8_t pr[25] = {0};
        pr[24] = 1;
        for (int i = 0; i < 600; i++)                   /* 600 PANEL_R of 35 bytes: 21,000, past the 16 KB the pipe holds */
            pg_send(RFM_PANEL_R, pr, 25);
        char nm[32];
        const uint32_t g = fm1pipe_offered(nm, sizeof nm, 0);
        uint8_t buf[20000];
        const int k = fm1pipe_read(g, buf, (int)sizeof buf);
        rfm_reader_t rd;
        rfm_reader_init(&rd);
        int whole = 0;
        for (int at = 0; at < k;) {
            at += (int)rfm_reader_feed(&rd, buf + at, (size_t)(k - at));
            uint8_t cmd;
            const uint8_t *b;
            size_t n;
            while (rfm_reader_next(&rd, &cmd, &b, &n))
                whole += cmd == RFM_PANEL_R && n == 25;
        }
        ok("pipe full: only whole messages in it", k > 0 && k % 35 == 0 && whole == k / 35 && rd.bad == 0 && rd.n == 0);
        ok("pipe full: the rest refused whole, and counted", fm1pipe_refused() - r0 == (uint32_t)(600 - whole));
        const uint8_t none[] = {0};
        fm1pipe_page_in(PAGE_CL, none, 1);
    }

    /* the row Off: the session ended and the connection closed */
    fd_test_cmd(FC_HOST_SET, -1, -1, 4, 0);
    run(400);
    ok("row Off: closed, the session ended", S.state == FM1L_OFF && U.sessions_ended >= 1);

    printf("frames %u, %u bytes of tiles, %u events\n", S.frames, S.frame_bytes, S.events);
    U.stop = 1;
    pthread_join(th, 0);
    printf(failed ? "fm1linktest: %d FAILED\n" : "fm1linktest: all passed\n", failed);
    return failed != 0;
}
