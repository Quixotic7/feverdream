/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* The FM-1 wire layer (plat/fm1/rfm_wire.c): framing, the screen's tiles, LEDs, events, discovery. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../plat/fm1/rfm_wire.h"

static int fails;
#define CHECK(c)                                                                                                   \
    do {                                                                                                           \
        if (!(c)) {                                                                                                \
            printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c);                                                     \
            fails++;                                                                                               \
        }                                                                                                          \
    } while (0)

static uint16_t unit[RFM_W * RFM_H];       /* the unit's screen, as the tests' stand-in decodes it */
static size_t bodies, biggest, last_flags;

static void to_unit(void *ctx, const uint8_t *b, size_t n)
{
    (void)ctx;
    CHECK(rfm_tiles_apply(unit, b, n) == 0);
    bodies++;
    if (n > biggest)
        biggest = n;
    last_flags = b[2];
}

static uint16_t want[RFM_W * RFM_H];

/* a screen in the style the surface draws: flat blocks of a few colours, 2 x 2 dots */
static void paint(unsigned seed, int colours)
{
    srand(seed);
    static const uint16_t PAL[] = {0x0883, 0x18E5, 0x0841, 0x2988, 0xEF3A, 0xF3C5, 0xF686, 0x4E8D,
                                   0x2E3A, 0x4C7E, 0x9BDF, 0xF2F4, 0xAE89, 0x39C8, 0x9D16, 0xEA47};
    for (int i = 0; i < RFM_W * RFM_H; i++)
        want[i] = PAL[0];
    for (int r = 0; r < 60; r++) {
        int x = rand() % 120 * 2, y = rand() % 120 * 2, w = (1 + rand() % 30) * 2, h = (1 + rand() % 20) * 2;
        uint16_t c = PAL[rand() % colours];
        for (int j = y; j < y + h && j < RFM_H; j++)
            for (int i = x; i < x + w && i < RFM_W; i++)
                want[j * RFM_W + i] = c;
    }
}

int main(void)
{
    /* framing: three messages fed byte by byte come out whole, with junk before them skipped */
    {
        uint8_t stream[200], body[8] = {1, 2, 3, 4, 5, 6, 7, 8};
        size_t n = 0;
        stream[n++] = 0x55;                                     /* junk */
        n += rfm_frame(stream + n, sizeof stream - n, RFM_ACK, 0, NULL, 0);
        n += rfm_frame(stream + n, sizeof stream - n, RFM_PANEL_EV, 1, body, 8);
        n += rfm_frame(stream + n, sizeof stream - n, RFM_FRAME_ACK, 2, body, 3);
        rfm_reader_t r;
        rfm_reader_init(&r);
        int got = 0;
        uint8_t cmds[3];
        size_t lens[3];
        for (size_t i = 0; i < n; i++) {
            rfm_reader_feed(&r, stream + i, 1);
            uint8_t cmd;
            const uint8_t *b;
            size_t len;
            while (rfm_reader_next(&r, &cmd, &b, &len) && got < 3)
                cmds[got] = cmd, lens[got] = len, got++;
        }
        CHECK(got == 3);
        CHECK(cmds[0] == RFM_ACK && lens[0] == 0);
        CHECK(cmds[1] == RFM_PANEL_EV && lens[1] == 8);
        CHECK(cmds[2] == RFM_FRAME_ACK && lens[2] == 3);
        CHECK(r.bad == 1);
        uint8_t h[16];
        CHECK(rfm_frame(h, sizeof h, RFM_SESSION, 0x01020304u, (const uint8_t *)"\x01\xB8\x0B", 3) == 13);
        CHECK(h[0] == 'R' && h[1] == 'F' && h[2] == 0x10 && h[3] == 0 && h[4] == 3 && h[5] == 0 && h[6] == 4);
    }

    /* the screen: whole frames bring the unit to the screen wanted, under the size limits, for several looks */
    {
        rfm_screen_t s;
        memset(&s, 0, sizeof s);
        rfm_screen_reset(&s);
        memset(unit, 0, sizeof unit);
        for (int round = 0; round < 12; round++) {
            paint(100 + round, round < 6 ? 8 : 16);
            int frames = 0;
            size_t tiles;
            do {
                bodies = 0;
                tiles = rfm_screen_frame(&s, want, RFM_BODY_MAX_TCP, RFM_FRAME_TILES_MAX, to_unit, NULL);
                if (tiles) {
                    frames++;
                    CHECK(tiles <= RFM_FRAME_TILES_MAX + 5 + 16 * 16 * 2);
                    CHECK(last_flags == 1);
                }
            } while (tiles && frames < 50);
            CHECK(memcmp(unit, want, sizeof unit) == 0);
            CHECK(memcmp(s.shown, want, sizeof unit) == 0);
            CHECK(biggest <= RFM_BODY_MAX_TCP);
            if (round == 0)
                printf("first screen: %d frames\n", frames);
        }
        /* nothing changed: nothing sent */
        bodies = 0;
        CHECK(rfm_screen_frame(&s, want, RFM_BODY_MAX_TCP, RFM_FRAME_TILES_MAX, to_unit, NULL) == 0 && bodies == 0);
        /* one dot changed: one small frame */
        want[1000] ^= 0xFFFF;
        bodies = 0;
        size_t t = rfm_screen_frame(&s, want, RFM_BODY_MAX_TCP, RFM_FRAME_TILES_MAX, to_unit, NULL);
        CHECK(t > 0 && t < 200 && bodies == 1 && memcmp(unit, want, sizeof unit) == 0);
        printf("one changed tile: %zu bytes\n", t);
        /* a malformed body is refused */
        uint8_t bad[] = {0, 0, 1, 1, 250, 0, 16, 16, RFM_ENC_FILL, 0, 0};
        CHECK(rfm_tiles_apply(unit, bad, sizeof bad) == -1);
    }

    /* LEDs: every button and key has its own place; levels land in their arrays */
    {
        int seen[RFM_NCOL][8] = {{0}};
        for (int id = 0; id < RFM_NBTN + RFM_NKEYS; id++) {
            int c;
            uint8_t bit;
            CHECK(rfm_led_place(id, &c, &bit));
            int r = __builtin_ctz(bit);
            CHECK(!seen[c][r]);
            seen[c][r] = 1;
        }
        uint8_t lv[RFM_NBTN + RFM_NKEYS] = {0}, b[45];
        lv[RFM_B_PLAY] = RFM_LED_LIT, lv[14 + 0] = RFM_LED_DIM, lv[14 + 26] = RFM_LED_FAINT;
        CHECK(rfm_body_leds(b, lv, 1) == 45);
        int c;
        uint8_t bit;
        rfm_led_place(RFM_B_PLAY, &c, &bit);
        CHECK(b[c] & bit);
        rfm_led_place(14, &c, &bit);
        CHECK(b[22 + c] & bit);
        rfm_led_place(14 + 26, &c, &bit);
        CHECK(b[33 + c] & bit);
        CHECK(b[44] == 1);
    }

    /* events: a key down at velocity 100, encoder 3 one detent clockwise (PROTOCOL.md's example), a button, MASTER */
    {
        const uint8_t ev[] = {0x9F, 0x3A, 0x64, 0xBE, 0x13, 0x41, 0x9E, 12, 127, 0x8E, 12, 0, 0xBE, 7, 0x40, 0xBE,
                              0x27, 0x00, 0x8F, 0x3A, 0, 0xAF, 0x35, 90};
        rfm_ev_t e[16];
        int hi = -1, n = rfm_parse_events(ev, sizeof ev, e, 16, &hi);
        CHECK(n == 7);
        CHECK(e[0].kind == RFM_EV_KEY && e[0].id == 5 && e[0].down && e[0].value == 100);
        CHECK(e[1].kind == RFM_EV_ENCODER && e[1].id == 3 && e[1].value == 1);
        CHECK(e[2].kind == RFM_EV_BUTTON && e[2].id == RFM_B_PLAY && e[2].down);
        CHECK(e[3].kind == RFM_EV_BUTTON && !e[3].down);
        CHECK(e[4].kind == RFM_EV_MASTER && e[4].value == 512);
        CHECK(e[5].kind == RFM_EV_KEY && !e[5].down);
        CHECK(e[6].kind == RFM_EV_KEY_PRESSURE && e[6].id == 0 && e[6].value == 90);
    }

    /* HELLO_R, PANEL_R, FRAME_ACK and discovery */
    {
        uint8_t h[67] = {0};
        memcpy(h, "RemoteFM1", 9);
        h[16] = 2;
        memcpy(h + 17, "0.4.1", 5);
        h[41] = 0x00, h[42] = 0x10;                             /* 4096 */
        memcpy(h + 43, "FM-1_729", 8);
        h[51] = 240, h[53] = 240, h[55] = 0x2C, h[56] = 0x76;   /* caps 0x762C */
        rfm_hello_t hh;
        CHECK(rfm_parse_hello(h, sizeof h, &hh));
        CHECK(hh.caps == 0x762C && (hh.caps & RFM_CAP_PANEL_EV) && hh.body_max == 4096 && hh.screen_w == 240);
        CHECK(!strcmp(hh.identity, "FM-1_729"));
        uint8_t p[25] = {0x01, 0, 0, 0, 0x00, 0x10, 5, 0, 0xFF, 0xFF};
        p[20] = 0xFF, p[21] = 0x03, p[24] = 7;
        rfm_panel_t pp;
        CHECK(rfm_parse_panel(p, sizeof p, &pp));
        CHECK(pp.keys == 1 && pp.buttons == 0x1000 && pp.enc[0] == 5 && pp.enc[1] == -1 && pp.master == 1023 && pp.flags == 7);
        uint8_t a[12] = {3, 0, RFM_ACK_RESET, 0, 0, 0, 0, 100, 0, 0, 0, 0};
        rfm_frame_ack_t aa;
        CHECK(rfm_parse_frame_ack(a, 12, &aa) && aa.frame == 3 && (aa.status & RFM_ACK_RESET) && aa.bytes == 100);
        const char *ans = "RFM1!\nname=FM-1 7938\nid=FM-1_72900\nver=0.4.1\nport=7740\nip=192.168.1.42\nbusy=0\nsession=0\n";
        rfm_found_t f;
        CHECK(rfm_parse_discovery(ans, strlen(ans), &f));
        CHECK(!strcmp(f.name, "FM-1 7938") && !strcmp(f.ip, "192.168.1.42") && f.port == 7740 && f.busy == 0);
        CHECK(!rfm_parse_discovery("RFM1?", 5, &f));
    }

    printf(fails ? "fm1wiretest: %d FAILED\n" : "fm1wiretest: all passed\n", fails);
    return fails != 0;
}
