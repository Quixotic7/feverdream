/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* The FM-1's wire protocol (rfm_wire.h), from RemoteFM1's docs/PROTOCOL.md. */
#include "rfm_wire.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

const uint8_t rfm_white_keys[16] = {0, 2, 4, 6, 7, 9, 11, 12, 14, 16, 18, 19, 21, 23, 24, 26};
const uint8_t rfm_black_keys[11] = {1, 3, 5, 8, 10, 13, 15, 17, 20, 22, 25};

static void put16(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static void put32(uint8_t *p, uint32_t v) { put16(p, v); put16(p + 2, v >> 16); }
static uint32_t get16(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8; }
static uint32_t get32(const uint8_t *p) { return get16(p) | get16(p + 2) << 16; }

/* ------------------------------------------------------------------------------------------- framing --- */
size_t rfm_frame(uint8_t *out, size_t room, uint8_t cmd, uint32_t seq, const uint8_t *body, size_t n)
{
    if (n > 0xFFFFu || RFM_HDR + n > room)
        return 0;
    out[0] = 'R', out[1] = 'F', out[2] = cmd, out[3] = 0;
    put16(out + 4, (uint32_t)n);
    put32(out + 6, seq);
    if (n)
        memcpy(out + RFM_HDR, body, n);
    return RFM_HDR + n;
}

void rfm_reader_init(rfm_reader_t *r) { memset(r, 0, sizeof *r); }

size_t rfm_reader_feed(rfm_reader_t *r, const uint8_t *p, size_t n)
{
    size_t room = sizeof r->buf - r->n, k = n < room ? n : room;
    memcpy(r->buf + r->n, p, k);
    r->n += k;
    return k;
}

static void drop(rfm_reader_t *r, size_t k)
{
    memmove(r->buf, r->buf + k, r->n - k);
    r->n -= k;
}

int rfm_reader_next(rfm_reader_t *r, uint8_t *cmd, const uint8_t **body, size_t *len)
{
    static uint8_t out[RFM_BODY_MAX_TCP + 64];
    for (;;) {
        if (r->n < RFM_HDR)
            return 0;
        if (r->buf[0] != 'R' || r->buf[1] != 'F' || r->buf[3] != 0) {      /* lost step: hunt for the next header */
            drop(r, 1);
            r->bad++;
            continue;
        }
        size_t n = get16(r->buf + 4);
        if (n > sizeof out) {
            drop(r, 1);
            r->bad++;
            continue;
        }
        if (r->n < RFM_HDR + n)
            return 0;
        *cmd = r->buf[2];
        memcpy(out, r->buf + RFM_HDR, n);
        *body = out;
        *len = n;
        drop(r, RFM_HDR + n);
        return 1;
    }
}

/* ------------------------------------------------------------------------------------------- messages --- */
size_t rfm_body_hello(uint8_t *b, const char *host)
{
    size_t n = host ? strlen(host) : 0;
    if (n > 16)
        n = 16;
    memcpy(b, host, n);
    return n;
}

size_t rfm_body_session(uint8_t *b, int start, uint16_t keepalive_ms)
{
    b[0] = start ? 1 : 0;
    put16(b + 1, keepalive_ms);
    return 3;
}

size_t rfm_body_touch(uint8_t *b, int velocity, int pressure)
{
    b[0] = (uint8_t)((velocity ? 1 : 0) | (pressure ? 2 : 0));
    return 1;
}

static void str_at(char *dst, size_t cap, const uint8_t *src, size_t n)
{
    size_t k = 0;
    while (k < n && k + 1 < cap && src[k])
        dst[k] = (char)src[k], k++;
    dst[k] = 0;
}

int rfm_parse_hello(const uint8_t *b, size_t n, rfm_hello_t *h)
{
    memset(h, 0, sizeof *h);
    if (n < 51)
        return 0;
    str_at(h->name, sizeof h->name, b, 16);
    h->proto = b[16];
    str_at(h->ver, sizeof h->ver, b + 17, 8);
    h->transports = b[25];
    h->sxq = (uint16_t)get16(b + 29);
    h->sx_max = (uint16_t)get16(b + 39);
    h->body_max = (uint16_t)get16(b + 41);
    str_at(h->identity, sizeof h->identity, b + 43, 8);
    if (n >= 67) {
        h->screen_w = (uint16_t)get16(b + 51), h->screen_h = (uint16_t)get16(b + 53);
        h->caps = (uint16_t)get16(b + 55);
        h->max_in_flight = b[57], h->session = b[58];
        str_at(h->fw_ver, sizeof h->fw_ver, b + 59, 8);
    }
    return strcmp(h->name, "RemoteFM1") == 0 && h->proto == 2;
}

int rfm_parse_frame_ack(const uint8_t *b, size_t n, rfm_frame_ack_t *a)
{
    if (n < 12)
        return 0;
    a->frame = (uint16_t)get16(b), a->status = b[2];
    a->draw_us = get32(b + 3), a->bytes = get32(b + 7), a->pending = b[11];
    return 1;
}

int rfm_parse_panel(const uint8_t *b, size_t n, rfm_panel_t *p)
{
    if (n < 25)
        return 0;
    p->keys = get32(b), p->buttons = (uint16_t)get16(b + 4);
    for (int e = 0; e < RFM_NENC; e++)
        p->enc[e] = (int16_t)get16(b + 6 + 2 * e);
    p->master = (uint16_t)get16(b + 20), p->battery_mv = (uint16_t)get16(b + 22), p->flags = b[24];
    return 1;
}

int rfm_parse_events(const uint8_t *b, size_t n, rfm_ev_t *ev, int max, int *master_hi)
{
    int k = 0;
    size_t i = 0;
    while (i < n && k < max) {
        uint8_t st = b[i];
        if (!(st & 0x80u) || i + 3 > n) {        /* whole messages only: skip what is not one */
            i++;
            continue;
        }
        uint8_t d1 = b[i + 1], d2 = b[i + 2];
        rfm_ev_t e = {RFM_EV_NONE, 0, 0, 0};
        if ((st == 0x9Fu || st == 0x8Fu) && d1 >= 53 && d1 < 53 + RFM_NKEYS) {
            e.kind = RFM_EV_KEY, e.id = (uint8_t)(d1 - 53), e.down = st == 0x9Fu && d2 > 0, e.value = d2;
        } else if (st == 0xAFu && d1 >= 53 && d1 < 53 + RFM_NKEYS) {
            e.kind = RFM_EV_KEY_PRESSURE, e.id = (uint8_t)(d1 - 53), e.value = d2;
        } else if ((st == 0x9Eu || st == 0x8Eu) && d1 < RFM_NBTN) {
            e.kind = RFM_EV_BUTTON, e.id = d1, e.down = st == 0x9Eu && d2 > 0;
        } else if (st == 0xBEu && d1 >= 16 && d1 < 16 + RFM_NENC) {
            e.kind = RFM_EV_ENCODER, e.id = (uint8_t)(d1 - 16), e.value = (int16_t)(d2 - 64);
        } else if (st == 0xBEu && d1 == 0x07u) {
            *master_hi = d2;
        } else if (st == 0xBEu && d1 == 0x27u && *master_hi >= 0) {
            e.kind = RFM_EV_MASTER, e.value = (int16_t)((((unsigned)*master_hi << 7) | d2) >> 4);
        }
        i += 3;
        if (e.kind != RFM_EV_NONE && !(e.kind == RFM_EV_ENCODER && e.value == 0))
            ev[k++] = e;
    }
    return k;
}

/* ------------------------------------------------------------------------------------------- LEDs --- */
/* the matrix id at (packed row bit, column): felucca-bsp boards/fm1/fm1_input.h FM1_KEYMAP (Leo Kuroshita,
 * Hügelton Instruments, MPL-2.0), as RemoteFM1's firmware states it; -1 none */
static const int8_t KEYMAP[6][RFM_NCOL] = {
    {-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1}, {5, 11, 4, 10, 3, 9, 2, 8, -1, -1, -1},
    {34, 35, 36, 37, 38, 40, 39, 13, 7, 6, 12},   {23, 24, 25, 26, 27, 28, 29, 30, 31, 32, 33},
    {0, 1, 15, 14, 17, 16, 19, 18, 20, 21, 22},   {-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1},
};
int rfm_led_place(int id, int *col, uint8_t *bit)
{
    for (int r = 0; r < 6; r++)
        for (int c = 0; c < RFM_NCOL; c++)
            if (KEYMAP[r][c] == id) {
                *col = c, *bit = (uint8_t)(1u << r);
                return 1;
            }
    return 0;
}

size_t rfm_body_leds(uint8_t *b, const uint8_t level[RFM_NBTN + RFM_NKEYS], int play_green)
{
    memset(b, 0, 45);
    for (int id = 0; id < RFM_NBTN + RFM_NKEYS; id++) {
        int c;
        uint8_t bit;
        if (!level[id] || !rfm_led_place(id, &c, &bit))
            continue;
        int arr = level[id] == RFM_LED_LIT ? 0 : level[id] == RFM_LED_MID ? 1 : level[id] == RFM_LED_DIM ? 2 : 3;
        b[arr * RFM_NCOL + c] |= bit;
    }
    b[44] = play_green ? 1 : 0;        /* PLAY's green LED: the flags byte's bit0 (PROTOCOL.md section 3) */
    return 45;
}

/* ------------------------------------------------------------------------------------------- the screen --- */
void rfm_screen_reset(rfm_screen_t *s) { memset(s->shown, 0, sizeof s->shown); }

#define T 16
#define NT (RFM_W / T)

static void be16(uint8_t *p, uint16_t c) { p[0] = (uint8_t)(c >> 8), p[1] = (uint8_t)c; }

/* one rectangle of want, its smallest encoding, into out (5-byte header + payload); returns its size */
static size_t encode_rect(uint8_t *out, const uint16_t *want, int x, int y, int w, int h)
{
    uint16_t pal[16];
    int np = 0, many = 0;
    for (int j = 0; j < h && !many; j++)
        for (int i = 0; i < w; i++) {
            uint16_t c = want[(y + j) * RFM_W + x + i];
            int k = 0;
            while (k < np && pal[k] != c)
                k++;
            if (k == np) {
                if (np == 16) {
                    many = 1;
                    break;
                }
                pal[np++] = c;
            }
        }
    size_t runs = 0;
    {
        uint16_t prev = 0;
        int len = 0;
        for (int j = 0; j < h; j++)
            for (int i = 0; i < w; i++) {
                uint16_t c = want[(y + j) * RFM_W + x + i];
                if (len && c == prev && len < 256)
                    len++;
                else {
                    runs += len ? 1 : 0;
                    prev = c, len = 1;
                }
            }
        runs++;
    }
    int bpp = np <= 2 ? 1 : np <= 4 ? 2 : 4;
    size_t raw = (size_t)w * h * 2, rle = runs * 3, palsz = many ? (size_t)-1 : 1 + 2u * np + (size_t)h * ((w * bpp + 7) / 8);
    out[0] = (uint8_t)x, out[1] = (uint8_t)y, out[2] = (uint8_t)w, out[3] = (uint8_t)h;
    uint8_t *p = out + 5;
    if (!many && np == 1) {
        out[4] = RFM_ENC_FILL;
        be16(p, pal[0]);
        return 5 + 2;
    }
    if (palsz <= rle && palsz <= raw) {
        out[4] = RFM_ENC_PAL;
        *p++ = (uint8_t)np;
        for (int k = 0; k < np; k++)
            be16(p, pal[k]), p += 2;
        int rowb = (w * bpp + 7) / 8;
        for (int j = 0; j < h; j++) {
            memset(p, 0, (size_t)rowb);
            for (int i = 0; i < w; i++) {
                uint16_t c = want[(y + j) * RFM_W + x + i];
                int k = 0;
                while (pal[k] != c)
                    k++;
                int bit = i * bpp;
                p[bit >> 3] |= (uint8_t)(k << (8 - bpp - (bit & 7)));
            }
            p += rowb;
        }
        return (size_t)(p - out);
    }
    if (rle <= raw) {
        out[4] = RFM_ENC_RLE;
        uint16_t prev = 0;
        int len = 0;
        for (int j = 0; j < h; j++)
            for (int i = 0; i < w; i++) {
                uint16_t c = want[(y + j) * RFM_W + x + i];
                if (len && c == prev && len < 256)
                    len++;
                else {
                    if (len)
                        *p++ = (uint8_t)(len - 1), be16(p, prev), p += 2;
                    prev = c, len = 1;
                }
            }
        *p++ = (uint8_t)(len - 1), be16(p, prev), p += 2;
        return (size_t)(p - out);
    }
    out[4] = RFM_ENC_RAW;
    for (int j = 0; j < h; j++)
        for (int i = 0; i < w; i++)
            be16(p, want[(y + j) * RFM_W + x + i]), p += 2;
    return (size_t)(p - out);
}

static int tile_differs(const rfm_screen_t *s, const uint16_t *want, int tx, int ty)
{
    for (int j = 0; j < T; j++)
        if (memcmp(s->shown + (ty * T + j) * RFM_W + tx * T, want + (ty * T + j) * RFM_W + tx * T, T * 2))
            return 1;
    return 0;
}

static void tile_take(rfm_screen_t *s, const uint16_t *want, int tx, int ty)
{
    for (int j = 0; j < T; j++)
        memcpy(s->shown + (ty * T + j) * RFM_W + tx * T, want + (ty * T + j) * RFM_W + tx * T, T * 2);
}

size_t rfm_screen_frame(rfm_screen_t *s, const uint16_t *want, size_t body_max, size_t tiles_max,
                        void (*emit)(void *ctx, const uint8_t *body, size_t len), void *ctx)
{
    static uint8_t body[RFM_BODY_MAX_TCP];
    uint8_t rect[5 + T * T * 2];
    if (body_max > sizeof body)
        body_max = sizeof body;
    size_t n = 4, total = 0;
    int nrects = 0, any = 0, cut = 0;
    uint16_t fr = s->frame;
    for (int ty = 0; ty < NT; ty++)
        for (int tx = 0; tx < NT; tx++) {
            if (!tile_differs(s, want, tx, ty))
                continue;
            size_t k = encode_rect(rect, want, tx * T, ty * T, T, T);
            if (any && total + k > tiles_max) {
                cut = 1;
                goto done;                         /* the rest goes in the next frame */
            }
            if (n + k > body_max || nrects == 255) {
                put16(body, fr), body[2] = 0, body[3] = (uint8_t)nrects;
                emit(ctx, body, n);
                n = 4, nrects = 0;
            }
            memcpy(body + n, rect, k);
            n += k, total += k, nrects++, any = 1;
            tile_take(s, want, tx, ty);
        }
done:
    s->cut = (uint8_t)cut;
    if (!any)
        return 0;
    put16(body, fr), body[2] = (uint8_t)(cut && s->hold ? 3 : 1), body[3] = (uint8_t)nrects;       /* END; and HOLD while tiles wait */
    emit(ctx, body, n);
    s->frame++;
    return total;
}

int rfm_tiles_apply(uint16_t *screen, const uint8_t *b, size_t n)
{
    if (n < 4)
        return -1;
    int nr = b[3];
    size_t i = 4;
    for (int r = 0; r < nr; r++) {
        if (i + 5 > n)
            return -1;
        int x = b[i], y = b[i + 1], w = b[i + 2], h = b[i + 3], enc = b[i + 4];
        i += 5;
        if (!w || !h || x + w > RFM_W || y + h > RFM_H)
            return -1;
        if (enc == RFM_ENC_FILL) {
            if (i + 2 > n)
                return -1;
            uint16_t c = (uint16_t)(b[i] << 8 | b[i + 1]);
            i += 2;
            for (int j = 0; j < h; j++)
                for (int q = 0; q < w; q++)
                    screen[(y + j) * RFM_W + x + q] = c;
        } else if (enc == RFM_ENC_RAW) {
            if (i + (size_t)w * h * 2 > n)
                return -1;
            for (int j = 0; j < h; j++)
                for (int q = 0; q < w; q++, i += 2)
                    screen[(y + j) * RFM_W + x + q] = (uint16_t)(b[i] << 8 | b[i + 1]);
        } else if (enc == RFM_ENC_PAL) {
            if (i + 1 > n)
                return -1;
            int np = b[i++];
            if (np < 2 || np > 16 || i + 2u * np > n)
                return -1;
            uint16_t pal[16];
            for (int k = 0; k < np; k++, i += 2)
                pal[k] = (uint16_t)(b[i] << 8 | b[i + 1]);
            int bpp = np <= 2 ? 1 : np <= 4 ? 2 : 4, rowb = (w * bpp + 7) / 8;
            if (i + (size_t)rowb * h > n)
                return -1;
            for (int j = 0; j < h; j++, i += rowb)
                for (int q = 0; q < w; q++) {
                    int bit = q * bpp, k = (b[i + (bit >> 3)] >> (8 - bpp - (bit & 7))) & ((1 << bpp) - 1);
                    if (k >= np)
                        return -1;
                    screen[(y + j) * RFM_W + x + q] = pal[k];
                }
        } else if (enc == RFM_ENC_RLE) {
            int left = w * h, at = 0;
            while (left > 0) {
                if (i + 3 > n)
                    return -1;
                int len = b[i] + 1;
                uint16_t c = (uint16_t)(b[i + 1] << 8 | b[i + 2]);
                i += 3;
                if (len > left)
                    return -1;
                for (int q = 0; q < len; q++, at++)
                    screen[(y + at / w) * RFM_W + x + at % w] = c;
                left -= len;
            }
        } else
            return -1;
    }
    return i == n ? 0 : -1;
}

/* ------------------------------------------------------------------------------------------- discovery --- */
static void field(const char *line, size_t len, const char *key, char *dst, size_t cap)
{
    size_t kl = strlen(key);
    if (len > kl && !memcmp(line, key, kl) && line[kl] == '=') {
        size_t v = len - kl - 1;
        if (v >= cap)
            v = cap - 1;
        memcpy(dst, line + kl + 1, v);
        dst[v] = 0;
    }
}

int rfm_parse_discovery(const char *s, size_t n, rfm_found_t *f)
{
    memset(f, 0, sizeof *f);
    f->port = RFM_TCP_PORT;
    if (n < 6 || memcmp(s, "RFM1!\n", 6))
        return 0;
    size_t i = 6;
    while (i < n) {
        size_t e = i;
        while (e < n && s[e] != '\n' && s[e] != '\r')
            e++;
        char num[12] = {0};
        field(s + i, e - i, "name", f->name, sizeof f->name);
        field(s + i, e - i, "id", f->id, sizeof f->id);
        field(s + i, e - i, "ver", f->ver, sizeof f->ver);
        field(s + i, e - i, "ip", f->ip, sizeof f->ip);
        field(s + i, e - i, "port", num, sizeof num);
        if (num[0])
            f->port = atoi(num), num[0] = 0;
        field(s + i, e - i, "busy", num, sizeof num);
        if (num[0])
            f->busy = atoi(num), num[0] = 0;
        field(s + i, e - i, "session", num, sizeof num);
        if (num[0])
            f->session = atoi(num);
        i = e + 1;
    }
    return 1;
}
