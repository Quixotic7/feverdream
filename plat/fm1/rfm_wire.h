/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* The FM-1 (RemoteFM1 Wi-Fi firmware) as a control surface: the bytes on the wire.
 *
 * Written from RemoteFM1's docs/PROTOCOL.md (protocol version 2, section 10: the Wi-Fi build), not from its host
 * library. Nothing here does I/O: it builds messages into a buffer and takes messages apart, so the Move host
 * (plat/fm1/fm1link.c) and the tests (tools/fm1wiretest.c) share it.
 *
 * Over TCP (port 7740) each message is the vendor bulk framing: 'R' 'F' <cmd> 00 <len16> <seq32> <body>, little
 * endian, seq counted from 0 on each connection in each direction. Discovery: "RFM1?" by UDP to 7741, answered
 * "RFM1!\n" and key=value lines. */
#ifndef RFM_WIRE_H
#define RFM_WIRE_H
#include <stddef.h>
#include <stdint.h>

#define RFM_TCP_PORT 7740
#define RFM_UDP_PORT 7741
#define RFM_HDR 10                       /* the bulk header */
#define RFM_BODY_MAX_TCP 4096            /* HELLO_R's bk_body_max over TCP: the longest body the unit takes */
#define RFM_FRAME_TILES_MAX 14000        /* one frame's TILES bodies at most (the unit keeps 16384 a frame) */
#define RFM_W 240
#define RFM_H 240
#define RFM_NCOL 11                      /* LED / matrix columns */
#define RFM_NKEYS 27                     /* note keys, key 0 = F3 */
#define RFM_NBTN 14
#define RFM_NENC 7

enum {                                   /* host -> unit */
    RFM_HELLO = 0x01, RFM_SESSION = 0x10, RFM_LEDS = 0x11, RFM_TILES = 0x12, RFM_PANEL_REQ = 0x13, RFM_TOUCH = 0x14,
    RFM_WIFI = 0x17,
};
enum {                                   /* unit -> host */
    RFM_HELLO_R = 0x41, RFM_ACK = 0x46, RFM_FRAME_ACK = 0x52, RFM_PANEL_R = 0x53, RFM_MIDI_IN = 0x54,
    RFM_PANEL_EV = 0x56, RFM_WIFI_R = 0x57,
};
enum {                                   /* HELLO_R caps */
    RFM_CAP_SHADOW = 1u << 0, RFM_CAP_HOLD = 1u << 7, RFM_CAP_PAL = 1u << 3, RFM_CAP_RLE = 1u << 2, RFM_CAP_PLAY_GREEN = 1u << 5,
    RFM_CAP_LED5 = 1u << 6, RFM_CAP_MIDI_IN = 1u << 9, RFM_CAP_TOUCH = 1u << 10, RFM_CAP_WIFI = 1u << 12,
    RFM_CAP_PANEL_EV = 1u << 13, RFM_CAP_NET_FRAMES = 1u << 14,
};
enum { RFM_ENC_RAW, RFM_ENC_FILL, RFM_ENC_PAL, RFM_ENC_RLE };   /* a TILES rectangle's encoding */

/* the 14 buttons by matrix id, as PROTOCOL.md section 4 numbers them */
enum {
    RFM_B_OCTDN, RFM_B_OCTUP, RFM_B_FX, RFM_B_SEL, RFM_B_ENV, RFM_B_LFO, RFM_B_EDIT, RFM_B_GLO, RFM_B_HOME,
    RFM_B_SAVE, RFM_B_ARP, RFM_B_SEQ, RFM_B_PLAY, RFM_B_REC,
};
/* the 7 encoders by matrix number (fm1-base's roles EN_SELECT .. EN_K4 turned round, RemoteFM1 rfm_main.c) */
enum { RFM_E_SELECT = 0, RFM_E_ALGO = 1, RFM_E_K1 = 2, RFM_E_K2 = 3, RFM_E_K3 = 4, RFM_E_K4 = 5, RFM_E_PRESETS = 6 };

/* the keys by colour, left to right (fm1-base include/plat.h, MPL-2.0): white W1..W16, black B1..B11 */
extern const uint8_t rfm_white_keys[16];
extern const uint8_t rfm_black_keys[11];

/* ------------------------------------------------------------------------------------------- framing --- */
/* one message: header + body into out (room bytes); returns its length, 0 when it does not fit */
size_t rfm_frame(uint8_t *out, size_t room, uint8_t cmd, uint32_t seq, const uint8_t *body, size_t n);

/* a stream reader: feed it what TCP gave, take whole messages out */
typedef struct {
    uint8_t buf[RFM_HDR + RFM_BODY_MAX_TCP + 64];
    size_t n;
    uint32_t bad;                        /* bytes thrown away hunting for a header */
} rfm_reader_t;
void rfm_reader_init(rfm_reader_t *r);
size_t rfm_reader_feed(rfm_reader_t *r, const uint8_t *p, size_t n);   /* how many bytes were taken */
/* the next whole message, or 0: *cmd, *body (into r's buffer, valid until the next call), *len */
int rfm_reader_next(rfm_reader_t *r, uint8_t *cmd, const uint8_t **body, size_t *len);

/* ------------------------------------------------------------------------------------------- messages --- */
size_t rfm_body_hello(uint8_t *b, const char *host);                              /* <= 16 bytes */
size_t rfm_body_session(uint8_t *b, int start, uint16_t keepalive_ms);
size_t rfm_body_touch(uint8_t *b, int velocity, int pressure);

typedef struct {
    char name[17], ver[9], identity[9], fw_ver[9];
    uint8_t proto, transports, session, max_in_flight;
    uint16_t screen_w, screen_h, caps, body_max;
    uint16_t sxq, sx_max;                /* SysEx packets free on the transport asked (<= 256 with transports bit4: Bluetooth); SysEx's longest body */
} rfm_hello_t;
int rfm_parse_hello(const uint8_t *b, size_t n, rfm_hello_t *h);                  /* 1 if it is RemoteFM1's */

typedef struct {
    uint16_t frame;
    uint8_t status, pending;
    uint32_t draw_us, bytes;
} rfm_frame_ack_t;
int rfm_parse_frame_ack(const uint8_t *b, size_t n, rfm_frame_ack_t *a);
#define RFM_ACK_ERROR 0x01u
#define RFM_ACK_RESET 0x02u              /* the unit's screen was reset: send the whole screen again */

typedef struct {
    uint32_t keys;
    uint16_t buttons, master, battery_mv;
    int16_t enc[RFM_NENC];               /* absolute detent counters, wrapping */
    uint8_t flags;                       /* bit0 session, bit1 velocity, bit2 pressure */
} rfm_panel_t;
int rfm_parse_panel(const uint8_t *b, size_t n, rfm_panel_t *p);

/* the panel's events (PANEL_EV over TCP; the same MIDI bytes as the USB MIDI port) */
typedef enum { RFM_EV_NONE, RFM_EV_KEY, RFM_EV_KEY_PRESSURE, RFM_EV_BUTTON, RFM_EV_ENCODER, RFM_EV_MASTER } rfm_ev_kind;
typedef struct {
    rfm_ev_kind kind;
    uint8_t id;                          /* key 0..26, button 0..13, encoder 0..6 */
    uint8_t down;                        /* KEY / BUTTON: 1 pressed, 0 let go */
    int16_t value;                       /* KEY: velocity 1..127; PRESSURE: 0..127; ENCODER: detents (+ clockwise);
                                          * MASTER: 0..1023 */
} rfm_ev_t;
/* decode a PANEL_EV body: up to max events into ev; the MASTER pot's two halves are put together across calls
 * through *master_hi (start it at -1) */
int rfm_parse_events(const uint8_t *b, size_t n, rfm_ev_t *ev, int max, int *master_hi);

/* ------------------------------------------------------------------------------------------- LEDs --- */
enum { RFM_LED_OFF, RFM_LED_FAINT, RFM_LED_DIM, RFM_LED_MID, RFM_LED_LIT };
/* the matrix id (button 0..13, key 14 + k) -> its LED's column and row bit; 0 if it has none */
int rfm_led_place(int id, int *col, uint8_t *bit);
/* the LEDS body (45 bytes) from a level per matrix id (41 of them) and PLAY's green */
size_t rfm_body_leds(uint8_t *b, const uint8_t level[RFM_NBTN + RFM_NKEYS], int play_green);

/* ------------------------------------------------------------------------------------------- the screen --- */
/* The screen as the host believes the unit shows it, and what to send to change it. Pixels are RGB565. A frame is
 * the 16 x 16 tiles that differ from the model, each the smallest of FILL, PAL (2..16 colours) and RLE (RAW
 * when nothing else is smaller), packed into TILES bodies of at most body_max bytes; END on the last. */
typedef struct {
    uint16_t shown[RFM_W * RFM_H];       /* what the unit shows (all black after a session start) */
    uint16_t frame;                      /* the next frame number */
    uint8_t hold;                        /* the unit takes TILES' HOLD (caps bit7): a frame that leaves tiles for the next ends END + HOLD,
                                          * so a change is shown whole (a Bluetooth link: PROTOCOL.md section 1) */
    uint8_t cut;                         /* out: the last frame left tiles for the next */
} rfm_screen_t;
void rfm_screen_reset(rfm_screen_t *s);  /* the unit's screen is black: send everything that is not */

/* calls emit(ctx, body, len) for each TILES body of one frame of the change from s->shown to want, at most
 * tiles_max bytes of tiles in all (the rest waits for the next frame: the tiles left are the ones still differing);
 * updates s->shown for what it sent. Returns the tiles' bytes, 0 when the screen already matches (nothing sent) */
size_t rfm_screen_frame(rfm_screen_t *s, const uint16_t *want, size_t body_max, size_t tiles_max,
                        void (*emit)(void *ctx, const uint8_t *body, size_t len), void *ctx);
/* apply a TILES body to a screen, as the unit would (the tests' check); -1 on a malformed body */
int rfm_tiles_apply(uint16_t *screen, const uint8_t *b, size_t n);

/* ------------------------------------------------------------------------------------------- discovery --- */
#define RFM_DISCOVER "RFM1?"
typedef struct {
    char name[24], id[16], ver[16], ip[16];
    int port, busy, session;
} rfm_found_t;
int rfm_parse_discovery(const char *s, size_t n, rfm_found_t *f);                 /* 1 if it is an answer */

#endif
