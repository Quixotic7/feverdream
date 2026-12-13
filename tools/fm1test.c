/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* The FM-1 control surface (core/fm1.c) driven as a host drives it (fd_fm1): the panel's events in, the screen, the
 * lights and the words out, checked against the engine. Writes each view as a picture to build/fm1shots/. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <zlib.h>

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

static uint16_t scr[FM1_W * FM1_H];
static uint8_t led[FM1_NLED];
static int green;
static uint32_t now = 1000;

static void step(int ms)                        /* time passes: the controls' own step, then the surface drawn */
{
    for (int i = 0; i < ms; i += 10) {
        now += 10;
        fd_ui_step(now);
    }
    fd_fm1(0, 0, scr, led, &green, now);
}
static void ev(int kind, int id, int down, int value)
{
    fm1_ev e = {(uint8_t)kind, (uint8_t)id, (uint8_t)down, (int16_t)value};
    fd_fm1(&e, 1, scr, led, &green, now);
}
static void button(int b) { ev(FM1_EV_BUTTON, b, 1, 0), step(20), ev(FM1_EV_BUTTON, b, 0, 0), step(20); }
static void key_tap(int k) { ev(FM1_EV_KEY, k, 1, 100), step(40), ev(FM1_EV_KEY, k, 0, 0), step(400); }
static void turn(int e, int d) { ev(FM1_EV_ENCODER, e, 0, d), step(20); }
static const int WHITE[16] = {0, 2, 4, 6, 7, 9, 11, 12, 14, 16, 18, 19, 21, 23, 24, 26}, BLACK[11] = {1, 3, 5, 8, 10, 13, 15, 17, 20, 22, 25};

#define RGB(h) ((uint16_t)((((h) >> 19) & 0x1F) << 11 | (((h) >> 10) & 0x3F) << 5 | (((h) >> 3) & 0x1F)))
static uint16_t at(int x, int y) { return scr[(2 * y) * FM1_W + 2 * x]; }       /* a dot of the page's 120 x 120 */

static int said(const char *what)               /* the words since last asked hold this */
{
    char w[512];
    int hit = 0;
    while (fd_say_take(w, sizeof w))
        if (strstr(w, what))
            hit = 1;
    return hit;
}

static void shot(const char *name)
{
    char path[200];
    mkdir("build", 0755), mkdir("build/fm1shots", 0755);
    snprintf(path, sizeof path, "build/fm1shots/%s.png", name);
    FILE *f = fopen(path, "wb");
    if (!f)
        return;
    const int w = FM1_W * 2, h = FM1_H * 2;     /* at 2x, nearest neighbour */
    static uint8_t raw[(FM1_W * 2 * 3 + 1) * FM1_H * 2];
    size_t n = 0;
    for (int y = 0; y < h; y++) {
        raw[n++] = 0;
        for (int x = 0; x < w; x++) {
            const uint16_t c = scr[(y / 2) * FM1_W + x / 2];
            raw[n++] = (uint8_t)((c >> 11) << 3), raw[n++] = (uint8_t)(((c >> 5) & 63) << 2), raw[n++] = (uint8_t)((c & 31) << 3);
        }
    }
    uLongf zn = compressBound(n);
    uint8_t *z = malloc(zn);
    compress2(z, &zn, raw, n, 9);
    uint8_t hdr[13] = {0, 0, 0, 0, 0, 0, 0, 0, 8, 2, 0, 0, 0};
    hdr[2] = (uint8_t)(w >> 8), hdr[3] = (uint8_t)w, hdr[6] = (uint8_t)(h >> 8), hdr[7] = (uint8_t)h;
    const struct { const char *t; const uint8_t *d; uint32_t n; } ch[3] = {{"IHDR", hdr, 13}, {"IDAT", z, (uint32_t)zn}, {"IEND", 0, 0}};
    fwrite("\x89PNG\r\n\x1a\n", 1, 8, f);
    for (int i = 0; i < 3; i++) {
        uint8_t b[4] = {(uint8_t)(ch[i].n >> 24), (uint8_t)(ch[i].n >> 16), (uint8_t)(ch[i].n >> 8), (uint8_t)ch[i].n};
        fwrite(b, 1, 4, f), fwrite(ch[i].t, 1, 4, f);
        if (ch[i].n)
            fwrite(ch[i].d, 1, ch[i].n, f);
        uLong crc = crc32(crc32(0, (const Bytef *)ch[i].t, 4), ch[i].d ? ch[i].d : (const Bytef *)"", ch[i].n);
        uint8_t cb[4] = {(uint8_t)(crc >> 24), (uint8_t)(crc >> 16), (uint8_t)(crc >> 8), (uint8_t)crc};
        fwrite(cb, 1, 4, f);
    }
    fclose(f);
    free(z);
}

int main(void)
{
    fd_init(0);
    fd_test_speech(1);
    step(200);
    said("");
    ok("off by default: the host opens nothing for an FM-1", fd_fm1_wanted() == 0);
    fd_test_cmd(FC_HOST_SET, -1, -1, 4, 1);
    ok("Setup's FM-1 row on (HOST_SET a 4)", fd_fm1_wanted() == 1);
    fd_test_cmd(FC_HOST_SET, -1, -1, 4, 0);

    fd_fm1_linked(1);
    step(20);
    ok("linked: said", said("FM-1 connected"));
    ok("the TRACK view first", fm1_view() == FM1_V_TRACK);
    ok("TRACK: the track's colour top left", at(2, 5) == RGB(0xf07a28));
    ok("TRACK: the panel on the navy ground", at(60, 60) != RGB(0x0f1219) && at(119, 119) == RGB(0x0f1219));
    shot("01-track");

    /* tracks on the black keys */
    ev(FM1_EV_KEY, BLACK[2], 1, 100), step(20), ev(FM1_EV_KEY, BLACK[2], 0, 0), step(20);
    ok("B3 chooses track 3", P.trk == 2 && C.trk == 2);
    ok("B3 lit, the others not lit", led[FM1_NB + BLACK[2]] == FM1_LED_LIT && led[FM1_NB + BLACK[0]] != FM1_LED_LIT);
    ok("the top bar in track 3's colour", at(2, 5) == RGB(0x4bd26b));

    /* a step on the white keys, as the Move's step button */
    const fd_clip *c = c_clip();
    const int was = c_step_on(C.trk, c, 4);
    key_tap(WHITE[4]);
    ok("W5 sets step 5", c_step_on(C.trk, c_clip(), 4) != was);
    fd_fm1(0, 0, scr, led, &green, now);
    ok("W5 lit with its step", led[FM1_NB + WHITE[4]] >= FM1_LED_MID);

    /* a knob: K1 turns the device's first knob, as the Move's knob 1 */
    fd_target g;
    if (c_target(0, &g)) {
        const float v0 = c_target_get(&g);
        turn(FM1_E_K1, 8);
        ok("K1 turns the Move's knob 1", fabsf(c_target_get(&g) - v0) > 1e-6f);
    } else
        ok("K1 turns the Move's knob 1 (the device has a first knob)", 0);
    shot("02-track-turned");

    /* SELECT walks the chain */
    const int dv0 = C.dev[C.trk];
    turn(FM1_E_SELECT, 1);
    ok("SELECT walks the chain", C.dev[C.trk] != dv0);
    turn(FM1_E_SELECT, -1);

    /* a step held: the top bar says so */
    ev(FM1_EV_KEY, WHITE[2], 1, 100), step(400);
    ok("a held step: green top bar", at(100, 1) == RGB(0x4bd26b) && c_held_steps(0) == 1);
    shot("03-track-step-held");
    ev(FM1_EV_KEY, WHITE[2], 0, 0), step(400);

    /* STEPS */
    button(FM1_B_SEQ);
    ok("SEQ: STEPS", fm1_view() == FM1_V_STEPS);
    shot("04-steps");

    /* SESSION, scenes on the white keys */
    button(FM1_B_SEQ);
    ok("SEQ again: SESSION", fm1_view() == FM1_V_SESSION);
    shot("05-session");

    /* MIX: K1 is the chosen track's level */
    button(FM1_B_EDIT);
    ok("EDIT: MIX", fm1_view() == FM1_V_MIX);
    const float lv = P.t[C.trk].level;
    turn(FM1_E_K1, -10);
    ok("MIX: K1 lowers track 3's level", P.t[C.trk].level < lv);
    ok("MIX: the level said", said("evel"));
    shot("06-mix");

    /* TRANSPORT: K1 the tempo; PLAY plays */
    button(FM1_B_ARP);
    ok("ARP: TRANSPORT", fm1_view() == FM1_V_TRANSPORT);
    const float bpm = P.bpm;
    turn(FM1_E_K1, 5);
    ok("TRANSPORT: K1 tempo +5", fabsf(P.bpm - bpm - 5) < 0.01f);
    button(FM1_B_PLAY);
    step(100);
    ok("PLAY plays, its light green", Q.playing && green && led[FM1_B_PLAY] == FM1_LED_LIT);
    shot("07-transport");
    button(FM1_B_PLAY);
    step(100);
    ok("PLAY again stops", !Q.playing && !green);

    /* KEYS: the keys play the track */
    button(FM1_B_HOME);
    button(FM1_B_HOME);
    ok("HOME twice: KEYS", fm1_view() == FM1_V_KEYS);
    ev(FM1_EV_KEY, 9, 1, 100), step(20);
    ok("KEYS: a key held lit", led[FM1_NB + 9] == FM1_LED_LIT);
    shot("08-keys");
    ev(FM1_EV_KEY, 9, 0, 0), step(20);
    button(FM1_B_OCTUP);
    ok("KEYS: OCT+ the octave", said("Octave 4"));

    /* BROWSE */
    button(FM1_B_SAVE);
    ok("SAVE: BROWSE", fm1_view() == FM1_V_BROWSE);
    shot("09-browse");

    /* Shift held: its map */
    button(FM1_B_HOME);
    ev(FM1_EV_BUTTON, FM1_B_GLO, 1, 0), step(400);
    ok("GLO held: the Shift map, yellow", at(100, 1) == RGB(0xf2d22e));
    shot("10-shift");
    ev(FM1_EV_BUTTON, FM1_B_GLO, 0, 0), step(20);
    ok("GLO let go: the view again", at(100, 1) != RGB(0xf2d22e));

    /* the link drops with a key held: everything let go, said */
    ev(FM1_EV_KEY, WHITE[6], 1, 100), step(50);
    fd_fm1_linked(0);
    step(400);
    ok("dropped: said", said("FM-1 lost"));
    ok("dropped: no step held", c_held_steps(0) == 0);

    printf(failed ? "fm1test: %d FAILED\n" : "fm1test: all passed\n", failed);
    return failed != 0;
}
