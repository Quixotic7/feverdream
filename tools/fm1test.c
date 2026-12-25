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
static void mv(int cc, int v) { const uint8_t k[4] = {0x0B, 0xB0, (uint8_t)cc, (uint8_t)v}; fd_midi_in(k); }     /* a Move control, as the surface sends it */
static void button(int b) { ev(FM1_EV_BUTTON, b, 1, 0), step(20), ev(FM1_EV_BUTTON, b, 0, 0), step(20); }
static void key_tap(int k) { ev(FM1_EV_KEY, k, 1, 100), step(40), ev(FM1_EV_KEY, k, 0, 0), step(400); }
static void turn(int e, int d) { ev(FM1_EV_ENCODER, e, 0, d), step(20); }
static const int WHITE[16] = {0, 2, 4, 6, 7, 9, 11, 12, 14, 16, 18, 19, 21, 23, 24, 26}, BLACK[11] = {1, 3, 5, 8, 10, 13, 15, 17, 20, 22, 25};

#define RGB(h) FM1_RGB(h)               /* a page colour as the FM-1 shows it (its contrast: fm1.h) */
static uint16_t at(int x, int y) { return scr[(2 * y) * FM1_W + 2 * x]; }       /* a dot of the page's 120 x 120 */

static int inks(int x0, int y0, int w, int h)   /* the page's ink (its words' colour) in a box: how many dots */
{
    int n = 0;
    for (int y = y0; y < y0 + h; y++)
        for (int x = x0; x < x0 + w; x++)
            n += at(x, y) == RGB(0xeae6d4);
    return n;
}
static int track_knob_peek(int k, fd_target *g) { return c_target(k, g); }      /* what the Move's knob k turns now (the FM-1's K1-K4, its first four) */
static int said(const char *what)               /* the words since last asked hold this */
{
    char w[512];
    int hit = 0;
    while (fd_say_take(w, sizeof w))
        if (strstr(w, what))
            hit = 1;
    return hit;
}

static int count477(const char *hay, const char *needle)       /* how many times needle is in hay (477) */
{
    int n = 0;
    for (const char *p = strstr(hay, needle); p; p = strstr(p + 1, needle))
        n++;
    return n;
}
static char w477[2048];
static void take477(void)                       /* the words since last asked, each followed by " | " (477) */
{
    char w[512];
    w477[0] = 0;
    while (fd_say_take(w, sizeof w))
        if (strlen(w477) + strlen(w) + 4 < sizeof w477)
            strcat(w477, w), strcat(w477, " | ");
}

/* What the Move's voice keeps of the words of one poll (R2, docs/M0-AUDIT.md 401): every word the queue gives, fed as plat/move/voice.c's
 * voice_say keeps them (a text with a colon is a value: it replaces the value waiting, and the next event drops it; an event is joined to the
 * events waiting), then joined as its speak_pending joins them. A stand-in of its rule, copied from plat/move/voice.c voice_say (lines 291-314)
 * and speak_pending (266-275): a change there needs the same change here. The host's voice is not linked here */
static const char *voice_keeps(void)
{
    static char ev[600], val[300], out[904];
    char w[512];
    ev[0] = val[0] = 0;
    while (fd_say_take(w, sizeof w)) {
        if (strchr(w, ':')) {
            snprintf(val, sizeof val, "%s", w);
            continue;
        }
        val[0] = 0;
        const size_t e = strlen(ev), n = strlen(w);
        if (e >= n && !strcmp(ev + e - n, w) && (e == n || ev[e - n - 1] == ' '))
            continue;
        if (e && e + 2 + n < sizeof ev)
            memcpy(ev + e, ". ", 3);
        else if (e)
            ev[0] = 0;
        strncat(ev, w, sizeof ev - strlen(ev) - 1);
    }
    snprintf(out, sizeof out, "%s%s%s", ev, ev[0] && val[0] ? ". " : "", val);
    return out;
}

/* GLO + white key w against the Move's own Shift + step w (R6, docs/M0-AUDIT.md 405; 377's GLO check): from the same state each, in state sc
 * (0 Note Mode, no mixer; 1 Note Mode, the mixer up on LEVEL; 2 Session Mode on CLIP; 3 Session Mode on LEVEL), a track shown. 1: the two
 * results the same (the Move's mode, mixer, page, bank, the returns' view, where the mixer was opened from, its list, its track settings page) */
static void sm_page(int p) { for (int i = 0; i < 12 && C.spg != p; i++) mv(14, C.spg < p ? 1 : 127), step(30); }
static void sm_mix(void)
{
    const uint8_t a[4] = {0x09, 0x90, N_STEP0 + 11, 100}, b[4] = {0x09, 0x80, N_STEP0 + 11, 0};
    mv(49, 127), step(20), fd_midi_in(a), step(30), fd_midi_in(b), step(30), mv(49, 0), step(30);
}
static void sm_home(void)                       /* Note Mode on the tracks, no mixer, no list, no track settings page */
{
    if (C.tset) {                               /* (Shift + step 3, the Move's own, shuts its track's settings page: the wheel is its there) */
        const uint8_t a[4] = {0x09, 0x90, N_STEP0 + 2, 100}, b[4] = {0x09, 0x80, N_STEP0 + 2, 0};
        mv(49, 127), step(20), fd_midi_in(a), step(30), fd_midi_in(b), step(30), mv(49, 0), step(30);
    }
    for (int i = 0; i < 3 && C.ov; i++)
        mv(51, 127), step(20), mv(51, 0), step(20);
    for (int i = 0; i < 3 && C.mixer; i++)
        sm_mix();
    if (C.sview)
        mv(49, 127), mv(50, 127), step(30), mv(50, 0), step(30), mv(49, 0), step(320);
    if (C.mode != MODE_NOTE) {
        sm_page(SP_CLIP);                       /* (on a mixer page a quick click flips the bank) */
        mv(50, 127), step(30), mv(50, 0), step(30);
    }
}
static void sm_latch(void)                      /* the Move's Shift latched: a double click, apart from any click before it */
{
    step(FD_DOUBLE_MS + FD_HOLD_MS + 100);
    mv(49, 127), step(20), mv(49, 0), step(60), mv(49, 127), step(20), mv(49, 0), step(30);
}
static int glo_is_shift(int w, int sc, int latch)       /* latch 1: the Move's Shift latched (a double click) in place of GLO held (413) */
{
    const uint8_t on[4] = {0x09, 0x90, (uint8_t)(N_STEP0 + w), 100}, off[4] = {0x09, 0x80, (uint8_t)(N_STEP0 + w), 0};
    int res[2][10];
    for (int who = 0; who < 2; who++) {
        sm_home();
        if (sc == 1)
            sm_mix(), sm_page(SP_LEVEL);
        else if (sc == 4)                       /* (4: Note Mode among the returns, return A shown) */
            mv(49, 127), mv(50, 127), step(30), mv(50, 0), step(30), mv(49, 0), step(320);
        else if (sc >= 2) {
            mv(50, 127), step(30), mv(50, 0), step(30);
            sm_page(sc == 2 ? SP_CLIP : SP_LEVEL);
        }
        int latched = 1;
        if (latch)
            sm_latch(), latched = C.shift_latch;
        if (who == 0 && latch)
            fd_midi_in(on), step(40), fd_midi_in(off), step(30);                            /* the Move's own, Shift latched */
        else if (who == 0)
            mv(49, 127), step(20), fd_midi_in(on), step(40), fd_midi_in(off), step(30), mv(49, 0), step(30);     /* the Move's own */
        else if (latch)
            key_tap(WHITE[w]);
        else
            ev(FM1_EV_BUTTON, FM1_B_GLO, 1, 0), step(20), key_tap(WHITE[w]), ev(FM1_EV_BUTTON, FM1_B_GLO, 0, 0), step(30);
        const int r[10] = {C.mode, C.mixer, C.spg, C.mixbank, C.sview, C.mix_from, C.ov, C.tset, C.shift_latch,
                           latched && !c_held_steps(0) && !C.shift.down};                   /* (no step and no Shift held after it: 414) */
        if (C.shift_latch)
            mv(49, 127), step(20), mv(49, 0), step(30);                                     /* (the latch let go: a press of Shift) */
        memcpy(res[who], r, sizeof r);
    }
    const int same = !memcmp(res[0], res[1], sizeof res[0]) && res[0][9] && res[1][9];
    if (!same)
        printf("     step %d, state %d%s: the Move's Shift + step mode %d mixer %d page %d bank %d returns %d from %d list %d settings %d latch %d clean %d; the FM-1's %d %d %d %d %d %d %d %d %d %d\n",
               w + 1, sc, latch ? " latched" : "", res[0][0], res[0][1], res[0][2], res[0][3], res[0][4], res[0][5], res[0][6], res[0][7], res[0][8], res[0][9],
               res[1][0], res[1][1], res[1][2], res[1][3], res[1][4], res[1][5], res[1][6], res[1][7], res[1][8], res[1][9]);
    sm_home();
    return same;
}

static int cr_slot(int t) { int sl = -1; for (int i = 0; i < FD_NMFX; i++) if (P.t[t].mfx[i] == MZ_CROOT) sl = i; return sl; }     /* CHORALROOT's place on track t */
static int cr_blob(int t) { const int sl = cr_slot(t); return sl >= 0 ? P.t[t].mblob[sl][0] & 255 : -1; }    /* its keys down in the device */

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
    ok("TRACK: the track's colour top left", at(2, 5) == RGB(0xff6e14));
    ok("TRACK: the panel on the navy ground", at(60, 60) != RGB(0x0f1219) && at(119, 119) == RGB(0x0f1219));
    shot("01-track");

    /* round 2: PRESETS the track; the black keys the devices */
    turn(FM1_E_PRESETS, 1), turn(FM1_E_PRESETS, 1);
    ok("PRESETS turns to track 3", P.trk == 2 && C.trk == 2 && said("Track 3"));
    fd_test_cmd(FC_INSERT_ADD, 2, -1, -1, 1), fd_test_cmd(FC_INSERT_ADD, 2, -1, -1, 2), step(20);   /* two effects: three devices */
    ok("the top bar in track 3's colour", at(2, 5) == RGB(0xffe61e));
    fd_test_cmd(FC_TRACK_COLOUR, 2, -1, 4, 0), step(20);
    ok(".. and in the colour it is given (TRACK_COLOUR, 549)", at(2, 5) == RGB(0x1edcbe));
    fd_test_cmd(FC_TRACK_COLOUR, 2, -1, -1, 0), step(20);
    ok(".. and in its own again", at(2, 5) == RGB(0xffe61e));
    {
        int lit = -1, dim = 0;
        for (int b = 0; b < 10; b++)
            if (led[FM1_NB + BLACK[b]] == FM1_LED_LIT)
                lit = b;
            else if (led[FM1_NB + BLACK[b]] == FM1_LED_DIM)
                dim++;
        ok("a black key lit for the chosen device, others there dim", lit >= 0 && dim >= 1);
        const int other = lit == 0 ? 1 : 0, dv0 = C.dev[C.trk];
        ev(FM1_EV_KEY, BLACK[other], 1, 100), step(20), ev(FM1_EV_KEY, BLACK[other], 0, 0), step(20);
        ok("another black key chooses its device", C.dev[C.trk] != dv0 && led[FM1_NB + BLACK[other]] == FM1_LED_LIT);
        ev(FM1_EV_KEY, BLACK[lit], 1, 100), step(20), ev(FM1_EV_KEY, BLACK[lit], 0, 0), step(20);
        ok("back to the first device", C.dev[C.trk] == dv0);
        /* a device's key held: K4 its power; ALGORITHM what can replace it, loaded on the release; PRESETS its presets */
        {
            int ins = -1;
            for (int b = 0; b < 10; b++)
                if (led[FM1_NB + BLACK[b]] == FM1_LED_DIM) { ins = b; break; }
            ev(FM1_EV_KEY, BLACK[ins], 1, 100), step(20);
            const int dvi = C.dev[C.trk], off0 = c_dev_off(C.trk, dvi);
            turn(FM1_E_K4, 1);
            ok("device key held + K4: it off", c_dev_off(C.trk, dvi) != off0);
            turn(FM1_E_K4, 1);
            ok("..again: on", c_dev_off(C.trk, dvi) == off0);
            turn(FM1_E_ALGO, 1);
            ok("device key held + ALGORITHM: the list of what can replace it", C.ov != 0);
            shot("20-swap-list");
            turn(FM1_E_ALGO, 1);
            const int kind0 = P.t[C.trk].ins[DV_INS_SLOT(dvi)];
            ev(FM1_EV_KEY, BLACK[ins], 0, 0), step(40);
            ok("..let go: the one pointed at takes its place", P.t[C.trk].ins[DV_INS_SLOT(dvi)] != kind0 && !C.ov);
            ev(FM1_EV_KEY, BLACK[lit], 1, 100), step(20), ev(FM1_EV_KEY, BLACK[lit], 0, 0), step(20);
        }
        said("");
        ev(FM1_EV_KEY, BLACK[lit], 1, 100), step(20), ev(FM1_EV_KEY, BLACK[lit], 0, 0), step(20);
        ok("its key again: the next page, said", said("Page 2"));
        shot("11-page-turned");
        ok("a page turned: the page dots in the top line for a moment", at(6, 18) == RGB(0xffe61e) || at(12, 18) == RGB(0xffe61e));
        step(1600);
        ok("..then the device's name again, no dots", at(6, 18) != at(12, 18) || at(6, 18) != RGB(0x2c3242));
        turn(FM1_E_SELECT, -1);
        ok("SELECT back: page 1 of the same device", said("Page 1") && C.dev[C.trk] == dv0);
        for (int i = 0; i < 20 && C.dev[C.trk] == dv0; i++)
            turn(FM1_E_SELECT, 1);
        ok("SELECT past the last page: the next device, page 1", C.dev[C.trk] != dv0 && said("Page 1"));
        turn(FM1_E_SELECT, -1);
        ok("..and back: the last page of the one before", C.dev[C.trk] == dv0);
        {   /* SEQ on a track whose notes bend: the Move has BEND between TRIG and CLIP, the FM-1 goes over it (809) */
            const int t = C.trk, d1 = C.dev[t], in1 = C.indev[t], pg1 = C.page[t][DV_SEQ];
            C.dev[t] = DV_SEQ, C.indev[t] = 1, C.page[t][DV_SEQ] = 0, step(40);
            turn(FM1_E_SELECT, -1);                     /* (the second half of the page before it may still be chosen: TRIG's first) */
            turn(FM1_E_SELECT, 1), said(""), turn(FM1_E_SELECT, 1);
            ok("SEQ where notes bend: TRIG's two pages, then CLIP, page 3 of 3: no BEND here", c_nb_has(t) && c_dev(t)->npage == 3 && C.dev[t] == DV_SEQ && C.page[t][DV_SEQ] == 2 && said("Page 3 of 3, CLIP"));
            turn(FM1_E_SELECT, -1);
            ok("..and back over it", C.dev[t] == DV_SEQ && C.page[t][DV_SEQ] == 0 && said("Page 2 of 3, TRIG"));
            const int seq1 = P.t[t].seq;
            P.t[t].seq = SQ_TUMBLE, step(40), turn(FM1_E_SELECT, -1), said("");
            for (int i = 0; i < 3; i++)
                turn(FM1_E_SELECT, 1);
            ok("TUMBLE where notes bend: the Move has BEND after its page, the FM-1 stays on that page", c_dev(t)->npage == 2 && C.dev[t] == DV_SEQ && C.page[t][DV_SEQ] == 0);
            C.page[t][DV_SEQ] = 1, step(40), said("");
            turn(FM1_E_SELECT, 1);
            const int there = C.page[t][DV_SEQ];
            turn(FM1_E_SELECT, -1);
            ok("..and the Move on BEND: SELECT back is TUMBLE's page, its last four", there == 1 && C.page[t][DV_SEQ] == 0 && said("Page 2 of 2, SHAPE"));
            P.t[t].seq = (uint8_t)seq1, step(40);
            C.dev[t] = d1, C.indev[t] = in1, C.page[t][DV_SEQ] = pg1, step(40);
        }
        for (int i = 0; i < 20; i++)
            turn(FM1_E_SELECT, -1);
        ok("SELECT before the first device's first page: it stays", C.dev[C.trk] == dv0);
    }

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
    turn(FM1_E_ALGO, 1);
    ok("ALGORITHM walks the chain", C.dev[C.trk] != dv0);
    turn(FM1_E_ALGO, -1);

    /* B11 clicked: the white keys play the scale, the steps stay as they were; clicked again, steps */
    said("");
    key_tap(BLACK[10]);
    ok("B11 click: the keys play", said("Keys play"));
    {
        const int was2 = c_step_on(C.trk, c_clip(), 6);
        ev(FM1_EV_KEY, WHITE[6], 1, 100), step(20);
        ok("a white key lit while it plays", led[FM1_NB + WHITE[6]] == FM1_LED_LIT);
        shot("12-keys-play");
        ev(FM1_EV_KEY, WHITE[6], 0, 0), step(20);
        ok("..and no step changed", c_step_on(C.trk, c_clip(), 6) == was2);
    }
    key_tap(BLACK[10]);
    ok("B11 again: steps", said("Keys are steps"));

    /* B11 held: the step view, yellow */
    ev(FM1_EV_KEY, BLACK[10], 1, 100), step(400);
    ok("B11 held: the step view", at(100, 1) == RGB(0xf2d22e));
    shot("13-b11-steps");
    ev(FM1_EV_KEY, BLACK[10], 0, 0), step(20);
    ok("B11 let go after a hold: no click", !said("Keys play"));

    /* F1 held: the same view, copy; a tap is the octave; F1 and F2 together, every note off */
    ev(FM1_EV_BUTTON, FM1_B_OCTDN, 1, 0), step(400);
    ok("F1 held: the step view", at(100, 1) == RGB(0xf2d22e));
    key_tap(WHITE[4]);
    ok("F1 + a white key: the step copied", said("copied"));
    shot("14-f1-copy");
    ev(FM1_EV_BUTTON, FM1_B_OCTDN, 0, 0), step(20);
    ok("F1 let go: Copy let go", !C.copy.down);
    button(FM1_B_OCTUP);
    ok("F2 tapped: the octave up", said("Octave 4"));
    ev(FM1_EV_BUTTON, FM1_B_OCTDN, 1, 0), step(20), ev(FM1_EV_BUTTON, FM1_B_OCTUP, 1, 0), step(20);
    ok("F1 and F2 together: all notes off", said("All notes off"));
    ev(FM1_EV_BUTTON, FM1_B_OCTUP, 0, 0), step(20), ev(FM1_EV_BUTTON, FM1_B_OCTDN, 0, 0), step(20);
    ok("..and no octave after it", !said("Octave"));

    /* Shift + SELECT: the tempo */
    {
        const float b0 = P.bpm;
        ev(FM1_EV_BUTTON, FM1_B_GLO, 1, 0), step(20);
        turn(FM1_E_SELECT, 2);
        ev(FM1_EV_BUTTON, FM1_B_GLO, 0, 0), step(20);
        ok("Shift + SELECT: the tempo", fabsf(P.bpm - b0 - 2) < 0.01f);
    }

    /* SEL held: the track's layout; CHROMATIC on, the keys play; SEL clicked, off */
    ev(FM1_EV_BUTTON, FM1_B_SEL, 1, 0), step(400);
    turn(FM1_E_SELECT, 1);
    ok("SEL held, SELECT: CHROMATIC", said("Chromatic"));
    shot("15-layouts");
    ev(FM1_EV_BUTTON, FM1_B_SEL, 0, 0), step(20);
    ok("SEL let go: the layout on", said("Layout for track 3: Chromatic") && led[FM1_B_SEL] == FM1_LED_LIT);
    ev(FM1_EV_KEY, BLACK[3], 1, 100), step(20);
    ok("CHROMATIC: a black key plays, lit", led[FM1_NB + BLACK[3]] == FM1_LED_LIT);
    shot("16-chromatic");
    ev(FM1_EV_KEY, BLACK[3], 0, 0), step(20);
    button(FM1_B_SEL);
    ok("SEL clicked: off, its light dim", said("Chromatic off") && led[FM1_B_SEL] == FM1_LED_DIM);
    button(FM1_B_SEL);
    ok("SEL clicked again: on", said("Chromatic on"));
    button(FM1_B_SEL);

    /* a step held: the top bar says so */
    ev(FM1_EV_KEY, WHITE[2], 1, 100), step(400);
    ok("a held step: green top bar", at(100, 1) == RGB(0x4bd26b) && c_held_steps(0) == 1);
    shot("03-track-step-held");
    ev(FM1_EV_KEY, WHITE[2], 0, 0), step(400);

    /* STEPS */
    button(FM1_B_SEQ);
    ok("SEQ: STEPS", fm1_view() == FM1_V_STEPS);
    shot("04-steps");
    /* STEPS: SELECT the bank; a knob with no step held is the track's own for new steps, with one held the step's */
    /* NOTES (first on a melodic track): a step held, K2 adds a note over the lowest, turned back it goes */
    {
        const int s5 = C.spage[C.trk] * 16 + 5;
        ev(FM1_EV_KEY, WHITE[5], 1, 100), step(400);
        int idx[FD_CHORD];
        if (!m_step_notes(c_clip(), s5, idx))
            ev(FM1_EV_KEY, BLACK[0], 1, 100), step(20), ev(FM1_EV_KEY, BLACK[0], 0, 0), step(20);
        const int n0 = m_step_notes(c_clip(), s5, idx);
        turn(FM1_E_K2, 4);
        ok("NOTES: K2 adds a note over the lowest", m_step_notes(c_clip(), s5, idx) == n0 + 1 && said("Note 2"));
        shot("21-steps-notes");
        turn(FM1_E_K2, -10);
        ok("NOTES: K2 turned back, it is out", m_step_notes(c_clip(), s5, idx) == n0 && said("Note 2 out"));
        ev(FM1_EV_KEY, BLACK[2], 1, 100), step(20);
        ok("STEPS, a melodic track: a black key with a step held toggles a scale note", m_step_notes(c_clip(), s5, idx) != n0);
        ev(FM1_EV_KEY, BLACK[2], 0, 0), step(20);
        ev(FM1_EV_KEY, WHITE[5], 0, 0), step(400);
    }
    turn(FM1_E_SELECT, 1), turn(FM1_E_SELECT, 1);
    ok("STEPS: SELECT, the TRIG bank said", said("TRIG: Chance, Condition"));
    {
        const int ch0 = P.t[C.trk].deftrig.chance ? P.t[C.trk].deftrig.chance : 100;
        turn(FM1_E_K1, -10);
        ok("STEPS: K1, no step held: the track's chance for new steps", P.t[C.trk].deftrig.chance && P.t[C.trk].deftrig.chance < ch0);
        {                                               /* an empty step held, a knob turned: the step put in, the value on it */
            const int s9 = C.spage[C.trk] * 16 + 9;
            int idx[FD_CHORD];
            fd_test_cmd(FC_STEP_CLEAR, C.trk, P.t[C.trk].clip_sel, s9, 0);
            ev(FM1_EV_KEY, WHITE[9], 1, 100), step(400);
            turn(FM1_E_K2, 3);
            ok("an empty step held, K2 turned: the step put in, its condition set",
               m_step_notes(c_clip(), s9, idx) > 0 && c_clip()->t[s9].cond != 0);
            ev(FM1_EV_KEY, WHITE[9], 0, 0), step(400);
        }
        ev(FM1_EV_KEY, WHITE[4], 1, 100), step(400);
        const int cond0 = c_clip()->t[C.spage[C.trk] * 16 + 4].cond;
        turn(FM1_E_K2, 2);
        ok("STEPS: K2 with step 5 held: its condition", c_clip()->t[C.spage[C.trk] * 16 + 4].cond != cond0 && said("Condition"));
        shot("17-steps-trig");
        ev(FM1_EV_KEY, WHITE[4], 0, 0), step(400);
    }
    turn(FM1_E_SELECT, 1), turn(FM1_E_SELECT, 1);
    /* B11 + B3: page 3, a new one past the clip's end */
    ev(FM1_EV_KEY, BLACK[10], 1, 100), step(20);
    ev(FM1_EV_KEY, BLACK[2], 1, 100), step(20), ev(FM1_EV_KEY, BLACK[2], 0, 0), step(20);
    ok("B11 + B3: page 3, new", C.spage[C.trk] == 2 && said("Page 3, new"));
    ev(FM1_EV_KEY, BLACK[10], 0, 0), step(20);
    ev(FM1_EV_KEY, BLACK[10], 1, 100), step(20), ev(FM1_EV_KEY, BLACK[0], 1, 100), step(20), ev(FM1_EV_KEY, BLACK[0], 0, 0), step(20);
    ev(FM1_EV_KEY, BLACK[10], 0, 0), step(20);
    /* a kit in STEPS: the black keys its pads in eights, B9 / B10 the bank; the LANE bank */
    turn(FM1_E_PRESETS, -1), turn(FM1_E_PRESETS, -1);
    ok("track 1, the kit", C.trk == 0 && P.t[0].type == TY_KIT);
    key_tap(BLACK[1]);
    ok("STEPS, a kit: B2 picks pad 2", (P.t[0].pad_sel & 31) == 1 && led[FM1_NB + BLACK[1]] == FM1_LED_LIT);
    key_tap(BLACK[9]);
    ok("B10: the next eight, pad 10", (P.t[0].pad_sel & 31) == 9);
    key_tap(BLACK[8]);
    ok("B9: back, pad 2", (P.t[0].pad_sel & 31) == 1);
    turn(FM1_E_SELECT, 1), turn(FM1_E_SELECT, 1), turn(FM1_E_SELECT, 1);
    ok("SELECT: the LANE bank on a kit", said("LANE, pad 2"));
    turn(FM1_E_K4, 1);
    ok("LANE: K4 the LANES sequencer", P.t[0].seq == SQ_LANES);
    turn(FM1_E_K1, 1), turn(FM1_E_K1, 1), turn(FM1_E_K1, 1);
    turn(FM1_E_K2, 2);
    ok("LANE: K1 the pad's lane length, K2 its rate", c_clip()->lane[1].len == 3 && c_clip()->lane[1].speed != 0);
    shot("18-steps-lane");
    turn(FM1_E_SELECT, 1);
    turn(FM1_E_PRESETS, 1), turn(FM1_E_PRESETS, 1);
    /* SCOPE: a detent is a step of KIND; its VIEW the first page, the picture over the whole screen, K1 still KIND */
    {
        fd_test_cmd(FC_INSERT_ADD, 2, -1, -1, IN_SCOPE), step(20);
        button(FM1_B_HOME);
        int ch[NCHAIN], dvs = -1;
        const int n = c_chain(2, ch);
        for (int i = 0; i < n; i++)
            if (DV_INS_SLOT(ch[i]) >= 0 && P.t[2].ins[DV_INS_SLOT(ch[i])] == IN_SCOPE)
                dvs = ch[i];
        C.dev[2] = dvs, C.indev[2] = 0, C.page[2][dvs] = 0, step(40);
        const int sl = DV_INS_SLOT(dvs);
        const float k0 = P.t[2].insp[sl][SC_KIND];
        step(1600);                                     /* (no knob turned lately) */
        said("");
        ok("SCOPE's page with knobs: no knob name over the picture at rest", inks(6, 27, 60, 9) == 0);
        turn(FM1_E_K1, 1);
        ok("SCOPE: one detent of K1, one step of KIND", lroundf(P.t[2].insp[sl][SC_KIND] - k0) == 1);
        ok("SCOPE: KIND turned, its name over the picture for a moment", inks(6, 27, 60, 9) > 20);
        turn(FM1_E_SELECT, -1);
        step(40);
        ok("SCOPE: SELECT back from the first page with knobs, the VIEW, said page 1", said("Page 1 of"));
        ok("SCOPE's VIEW: the whole screen, no top bar (no words along the top)", inks(0, 0, 120, 12) == 0);
        turn(FM1_E_K1, 1);
        ok("SCOPE's VIEW: K1 is still KIND", lroundf(P.t[2].insp[sl][SC_KIND] - k0) == 2);
        shot("24-scope-view");
        turn(FM1_E_SELECT, 1);
        ok("SCOPE: SELECT on from the VIEW, page 2, with knobs", said("Page 2 of"));
        /* chosen again by its black key, from another device: its first page, the VIEW */
        turn(FM1_E_SELECT, -1), turn(FM1_E_SELECT, -1);
        said("");
        int dk[10], kb = -1;
        for (int i = 0; i < 10; i++) dk[i] = -1;
        for (int i = 0, m = 0; i < n && m < 10; i++)
            if (ch[i] != DV_MACS && ch[i] != DV_SEQ && ch[i] != DV_MIX && ch[i] != DV_ADD && ch[i] != DV_MADD && ch[i] != DV_MODADD)
                dk[m] = ch[i], kb = ch[i] == dvs ? m : kb, m++;
        C.page[2][dvs] = 0;
        ok("SCOPE: walked off it", C.dev[2] != dvs);
        if (kb >= 0) {
            ev(FM1_EV_KEY, BLACK[kb], 1, 100), step(20), ev(FM1_EV_KEY, BLACK[kb], 0, 0), step(20);
            turn(FM1_E_K1, 1);
            ok("SCOPE chosen by its key: the VIEW (K1 KIND, said over the picture)", C.dev[2] == dvs && lroundf(P.t[2].insp[sl][SC_KIND] - k0) == 3);
        }
        button(FM1_B_SEQ);
    }
    /* ENV: the track's macros, the belt's MACROS (docs/M0-AUDIT.md 203) */
    {
        const int dwas = C.dev[C.trk];
        button(FM1_B_ENV);
        const float m0 = P.t[C.trk].mac[0];
        turn(FM1_E_K1, 8);
        ok("ENV: the track's MACROS, K1 its first", C.dev[C.trk] == DV_MACS && P.t[C.trk].mac[0] != m0);
        shot("25-macros");
        C.dev[C.trk] = dwas;
        button(FM1_B_HOME);
    }
    /* EQ 8: the whole curve in the well */
    {
        fd_test_cmd(FC_INSERT_ADD, 2, -1, -1, IN_EQ8), step(20);
        button(FM1_B_HOME);
        int ch[NCHAIN];
        const int n = c_chain(2, ch);
        for (int i = 0; i < n; i++)
            if (DV_INS_SLOT(ch[i]) >= 0 && P.t[2].ins[DV_INS_SLOT(ch[i])] == IN_EQ8)
                C.dev[2] = ch[i], C.indev[2] = 0;
        step(40);
        shot("19-eq8");
        int lit = 0;
        for (int x = 6; x < 114; x++)
            lit += at(x, 40) == RGB(0xffe61e) || at(x, 41) == RGB(0xffe61e) || at(x, 42) == RGB(0xffe61e);
        ok("EQ 8: its curve across the well", lit > 50);
        button(FM1_B_SEQ);
    }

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
    ev(FM1_EV_KEY, BLACK[1], 1, 100), step(400), ev(FM1_EV_KEY, BLACK[1], 0, 0), step(20);
    ok("MIX: B2 held mutes track 2", P.t[1].mute && said("Track 2 muted"));
    ev(FM1_EV_KEY, BLACK[1], 1, 100), step(400), ev(FM1_EV_KEY, BLACK[1], 0, 0), step(20);
    ok("MIX: held again unmutes it", !P.t[1].mute);
    ev(FM1_EV_KEY, BLACK[2], 1, 100), step(20), ev(FM1_EV_KEY, BLACK[2], 0, 0), step(20);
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

    /* TRANSPORT: K2 the clip's swing, K4 record quantize */
    button(FM1_B_ARP);
    turn(FM1_E_K2, 5);
    ok("TRANSPORT: K2 swing, the clip's SWING function", said("Swing"));
    turn(FM1_E_K4, 1);
    ok("TRANSPORT: K4 record quantize on", C.set_recq == 1 && said("Record quantize on"));
    turn(FM1_E_K4, -1);
    shot("22-transport");

    /* FX: the buses */
    button(FM1_B_FX);
    ok("FX: the buses view, the Move's mixer on return A", fm1_view() == FM1_V_FX && C.mixer && C.spg == SP_RA);
    {
        fd_target g;
        if (c_target(0, &g)) {
            const float v0 = c_target_get(&g);
            turn(FM1_E_K1, 6);
            ok("FX: K1 turns return A's first value", fabsf(c_target_get(&g) - v0) > 1e-6f);
        } else
            ok("FX: return A has a first value", 0);
    }
    shot("23-fx");
    key_tap(BLACK[2]);
    ok("FX: B3 the master", C.spg == SP_MASTER && said("master"));
    button(FM1_B_HOME);
    ok("out of FX: the Move's mixer closed", !C.mixer);
    button(FM1_B_HOME);

    /* KEYS: the keys play the track */
    button(FM1_B_HOME);
    button(FM1_B_HOME);
    ok("HOME twice: KEYS", fm1_view() == FM1_V_KEYS);
    ev(FM1_EV_KEY, 9, 1, 100), step(20);
    ok("KEYS: a key held lit", led[FM1_NB + 9] == FM1_LED_LIT);
    shot("08-keys");
    ev(FM1_EV_KEY, 9, 0, 0), step(20);
    button(FM1_B_OCTUP);
    ok("KEYS: OCT+ the octave", said("Octave 5"));

    /* BROWSE */
    button(FM1_B_SAVE);
    ok("SAVE: BROWSE, its first tab's list open", fm1_view() == FM1_V_BROWSE && C.ov);
    shot("09-browse");
    turn(FM1_E_PRESETS, 1);
    ok("BROWSE: PRESETS, the KITS tab", said("Kits"));
    turn(FM1_E_PRESETS, -1);
    button(FM1_B_OCTDN);

    /* Shift held: its map */
    button(FM1_B_HOME);
    ev(FM1_EV_BUTTON, FM1_B_GLO, 1, 0), step(400);
    ok("GLO held: the Shift map, yellow", at(100, 1) == RGB(0xf2d22e));
    shot("10-shift");
    ev(FM1_EV_BUTTON, FM1_B_GLO, 0, 0), step(20);
    ok("GLO let go: the view again", at(100, 1) != RGB(0xf2d22e));

    /* BETA-18-REVIEW A1 (docs/M0-AUDIT.md 284): a return's options list, or its modulators' list, left with Back on the
     * Move, the tracks again; then the FM-1's device list on the track's effect, or on its modulator, is the track's */
    {
        const int t = C.trk, r0 = P.ret_ins[0], m0 = mm_mod_n(&P.sxm[0]);
        int b, kind0;
        if (fm1_view() != FM1_V_TRACK)
            button(FM1_B_HOME);
        mv(49, 127), mv(50, 127), step(30), mv(50, 0), step(30), mv(49, 0), step(320);     /* Shift + Note: the returns */
        ok("A1: among the returns", c_sview());
        mv(49, 127), mv(3, 127), step(30), mv(3, 0), step(30), mv(49, 0), step(30);       /* Shift + a press: its options list */
        ok("A1: return A's options list", C.ov == OV_FXOPT && C.fx_sx);
        mv(51, 127), step(30), mv(51, 0), step(30);                                        /* Back */
        mv(49, 127), mv(50, 127), step(30), mv(50, 0), step(30), mv(49, 0), step(320);     /* Shift + Note: the tracks */
        ok("A1: the tracks again, no list", !c_sview() && !C.ov && C.trk == t && fm1_view() == FM1_V_TRACK);
        for (b = 0; b < 10; b++) {                                                          /* the track's effect, by its key on the FM-1 */
            ev(FM1_EV_KEY, BLACK[b], 1, 100), step(20), ev(FM1_EV_KEY, BLACK[b], 0, 0), step(20);
            if (DV_INS_SLOT(C.dev[t]) >= 0)
                break;
        }
        kind0 = P.t[t].ins[DV_INS_SLOT(C.dev[t])];
        ev(FM1_EV_KEY, BLACK[b], 1, 100), step(20);                                         /* held + ALGORITHM: what can replace it */
        turn(FM1_E_ALGO, 1), turn(FM1_E_ALGO, 1);
        ev(FM1_EV_KEY, BLACK[b], 0, 0), step(40);
        ok("A1: the FM-1's ALGORITHM on the track's effect replaces the track's", P.t[t].ins[DV_INS_SLOT(C.dev[t])] != kind0);
        ok("A1: .. and return A's effect is as it was", P.ret_ins[0] == r0);
        c_fm1_cmd(FC_MOD, t, -1, 1, -1, 1, 0), step(20);                                    /* a modulator on the track */
        mv(49, 127), mv(50, 127), step(30), mv(50, 0), step(30), mv(49, 0), step(320);     /* the returns: the modulators' + */
        for (int i = 0; i < 12 && C.sxsel[C.strk] != SXB_MODADD; i++)
            mv(14, 1), step(30);
        mv(3, 127), step(30), mv(3, 0), step(30);
        ok("A1: return A's modulators' list", C.ov == OV_MOD && C.mod_sx);
        mv(51, 127), step(30), mv(51, 0), step(30);
        mv(49, 127), mv(50, 127), step(30), mv(50, 0), step(30), mv(49, 0), step(320);     /* the tracks */
        for (b = 0; b < 10; b++) {
            ev(FM1_EV_KEY, BLACK[b], 1, 100), step(20), ev(FM1_EV_KEY, BLACK[b], 0, 0), step(20);
            if (DV_MOD_SLOT(C.dev[t]) >= 0)
                break;
        }
        kind0 = P.t[t].mod[DV_MOD_SLOT(C.dev[t])];
        ev(FM1_EV_KEY, BLACK[b], 1, 100), step(20);
        turn(FM1_E_ALGO, 1), turn(FM1_E_ALGO, 1);
        ev(FM1_EV_KEY, BLACK[b], 0, 0), step(40);
        ok("A1: the FM-1's ALGORITHM on the track's modulator replaces the track's", P.t[t].mod[DV_MOD_SLOT(C.dev[t])] != kind0);
        ok("A1: .. and return A gains no modulator", mm_mod_n(&P.sxm[0]) == m0);
        said("");
    }

    /* BETA-18-REVIEW-3 U5 (docs/M0-AUDIT.md 328): STEPS among the returns shows and edits return A's clip, as the Move's steps do: a white
     * key puts the step there and changes only what is drawn; a knob's value lands on return A's step; LENGTH works; velocity is refused in
     * the Move's words. A track shown again: its own steps, as before */
    {
        const int t = C.trk, tp = P.t[t].type == TY_KIT ? 36 + (P.t[t].pad_sel & (FD_NPAD - 1)) : 60, ts = C.spage[t] * 16;
        static fd_clip tw;
        int idx[FD_CHORD], i, n;
        if (fm1_view() != FM1_V_TRACK)
            button(FM1_B_HOME);
        fd_test_cmd(FC_STEP_CLEAR, t, P.t[t].clip_sel, ts + 3, 0);
        c_fm1_cmd(FC_NOTE_PUT, t, P.t[t].clip_sel, ts + 5, tp, 100, 0), step(20);       /* the track: a step 6, no step 4 */
        tw = *c_trk_clip();
        mv(49, 127), mv(50, 127), step(30), mv(50, 0), step(30), mv(49, 0), step(320);     /* Shift + Note: the returns */
        ok("U5: among the returns, return A's steps", c_lo() == FD_NT);
        const int k0 = c_lo_sel(FD_NT), b0 = C.spage[FD_NT] * 16;
        fd_clip *rc = &P.sclip[0][k0];
        fd_test_cmd(FC_STEP_CLEAR, FD_NT, k0, b0 + 3, 0), fd_test_cmd(FC_STEP_CLEAR, FD_NT, k0, b0 + 5, 0), step(20);
        said("");
        button(FM1_B_SEQ);
        ok("U5: STEPS names return A", fm1_view() == FM1_V_STEPS && said("FM-1, steps, Return A"));
        key_tap(WHITE[3]);                                                                  /* a white key: return A's step 4 */
        ok("U5: a white key puts the step on return A's clip; the track's clip as it was",
           m_step_notes(rc, b0 + 3, idx) == 1 && !memcmp(&tw, c_trk_clip(), sizeof tw));
        ok("U5: the keys' lights are return A's steps: 4 lit, the track's 6 not",
           led[FM1_NB + WHITE[3]] >= FM1_LED_MID && led[FM1_NB + WHITE[5]] < FM1_LED_DIM);
        ev(FM1_EV_KEY, WHITE[3], 1, 100), step(400);                                        /* step 4 held */
        for (i = 0; i < 4; i++) {
            turn(FM1_E_SELECT, 1);
            if (said("TRIG:"))
                break;
        }
        const int ch0 = rc->t[b0 + 3].chance ? rc->t[b0 + 3].chance : 100;
        turn(FM1_E_K1, -10);
        ok("U5: K1 with the step held: the chance of return A's step; the track's clip as it was",
           rc->t[b0 + 3].chance && rc->t[b0 + 3].chance < ch0 && !memcmp(&tw, c_trk_clip(), sizeof tw));
        step(20);
        ok("U5: the drawn bars are return A's: step 4 a bar, the track's 6 none", at(4 + 3 * 7 + 2, 60) != RGB(0x0b0d13) && at(4 + 5 * 7 + 2, 60) == RGB(0x0b0d13));
        shot("22-steps-return");
        for (i = 0; i < 4; i++) {
            turn(FM1_E_SELECT, 1);
            if (said("STEP:"))
                break;
        }
        n = m_step_notes(rc, b0 + 3, idx);
        const int len0 = n ? rc->n[idx[0]].len : -1, vel0 = n ? rc->n[idx[0]].vel : -1;
        turn(FM1_E_K2, 2);
        n = m_step_notes(rc, b0 + 3, idx);
        ok("U5: LENGTH: return A's step longer", n == 1 && rc->n[idx[0]].len > len0);
        turn(FM1_E_K1, 3);
        n = m_step_notes(rc, b0 + 3, idx);
        ok("U5: VELOCITY: refused in the Move's words, the step as it was", n == 1 && rc->n[idx[0]].vel == vel0 && said("NO VELOCITY"));
        ev(FM1_EV_KEY, BLACK[2], 1, 100), step(20), ev(FM1_EV_KEY, BLACK[2], 0, 0), step(20);     /* (338: the black keys' note path, guarded) */
        n = m_step_notes(rc, b0 + 3, idx);
        ok("U5 (338): a black key with the step held: refused, NO NOTE; return A's step and the track's clip as they were",
           n == 1 && rc->n[idx[0]].pitch == 60 && said("NO NOTE") && !memcmp(&tw, c_trk_clip(), sizeof tw));
        ev(FM1_EV_KEY, WHITE[3], 0, 0), step(400);
        ok("U5: .. and the track's clip as it was", !memcmp(&tw, c_trk_clip(), sizeof tw));
        shot("23-steps-return-dark");                                                       /* its name, the meter, VEL dark */
        mv(49, 127), mv(50, 127), step(30), mv(50, 0), step(30), mv(49, 0), step(320);     /* the tracks again */
        step(20);
        ok("U5: a track shown: its own steps again, 6 lit and 4 not", c_lo() == t && led[FM1_NB + WHITE[5]] >= FM1_LED_MID && led[FM1_NB + WHITE[3]] < FM1_LED_DIM);
        fd_test_cmd(FC_STEP_CLEAR, FD_NT, k0, b0 + 3, 0), fd_test_cmd(FC_STEP_CLEAR, t, P.t[t].clip_sel, ts + 5, 0), step(20);
        said("");
    }

    /* BETA-18-REVIEW-3 V3 (docs/M0-AUDIT.md 331): a scene whose only clip is return A's: playing, its light lit; stopped, dim (it holds a
     * clip); the Move's scene question asks every lane owner */
    {
        static int16_t au[2 * 512];
        int r = -1, i, lo;
        for (i = FD_NC - 1; i >= 0 && r < 0; i--) {    /* a row nothing holds */
            int any = 0;
            for (lo = 0; lo < FD_NT; lo++)
                any |= c_clip_has(lo, i);
            for (lo = 0; lo < 3; lo++)
                any |= !m_clip_empty(&P.sclip[lo][i]);
            if (!any)
                r = i;
        }
        c_fm1_cmd(FC_PARAM_SET, FD_NT, r, 1, 0, (int)P.id_fx[0], 0.7f), P.sclip[0][r].used = 1;     /* return A: a lock in row r */
        c_fm1_cmd(FC_PLAY, -1, -1, 1, 0, 0, 0);
        c_fm1_cmd(FC_SCENE, -1, -1, r, 0, 0, 0);
        for (i = 0; i < 300; i++)
            fd_audio(au, 512);
        while (fm1_view() != FM1_V_SESSION)
            button(FM1_B_SEQ);
        step(20);
        ok("V3: return A plays the scene, the only clip of its row", Q.sx[0].clip == r);
        ok("V3: .. the scene counts as playing, its light lit", c_scene_playing(r) && led[FM1_NB + WHITE[r]] == FM1_LED_LIT);
        c_fm1_cmd(FC_PLAY, -1, -1, 0, 0, 0, 0), step(20);
        ok("V3: stopped, its light dim: the row holds a clip", led[FM1_NB + WHITE[r]] == FM1_LED_DIM);
        c_fm1_cmd(FC_CLIP_OP, FD_NT, r, 0, 0, 0, 0), step(20);
        button(FM1_B_HOME);
        said("");
    }

    /* BETA-18-REVIEW-4 Y1 (docs/M0-AUDIT.md 340): the Move in Session Mode, its knob page on RETURN A, the FM-1 in STEPS: what it shows is
     * return A's steps, and a white key puts return A's step there; the Move stays in Session Mode on that page and the track's clip is as
     * it was. The same key with the Move on the tracks' clips (CLIP): Note Mode, the track's step, as before */
    {
        const int t = C.trk, ts = C.spage[t] * 16;
        static fd_clip tw;
        int idx[FD_CHORD];
        if (C.sview)
            mv(49, 127), mv(50, 127), step(30), mv(50, 0), step(30), mv(49, 0), step(320);     /* (the tracks) */
        while (fm1_view() != FM1_V_STEPS)
            button(FM1_B_SEQ);
        fd_test_cmd(FC_STEP_CLEAR, t, P.t[t].clip_sel, ts + 2, 0), step(20);
        tw = *c_trk_clip();
        mv(50, 127), step(30), mv(50, 0), step(30);                                         /* the Move's mode: Session */
        for (int i = 0; i < 12 && C.spg != SP_RA; i++)
            mv(14, C.spg < SP_RA ? 1 : 127), step(30);                                      /* its wheel: the knob page RETURN A */
        ok("Y1: the Move in Session Mode on RETURN A's page; the view return A's", C.mode == MODE_SESSION && C.spg == SP_RA && c_lo() == FD_NT);
        const int k0 = c_lo_sel(FD_NT), b0 = C.spage[FD_NT] * 16;
        fd_clip *rc = &P.sclip[0][k0];
        fd_test_cmd(FC_STEP_CLEAR, FD_NT, k0, b0 + 2, 0), step(20);
        said("");
        key_tap(WHITE[2]);
        ok("Y1: a white key puts return A's step 3, as the picture shows; the track's clip as it was",
           c_step_on(FD_NT, rc, b0 + 2) && !memcmp(&tw, c_trk_clip(), sizeof tw));
        ok("Y1: .. and the Move stays in Session Mode on RETURN A's page", C.mode == MODE_SESSION && C.spg == SP_RA && !C.mixer);
        fd_test_cmd(FC_STEP_CLEAR, FD_NT, k0, b0 + 2, 0), step(20);
        for (int i = 0; i < 12 && C.spg != SP_CLIP; i++)
            mv(14, C.spg < SP_CLIP ? 1 : 127), step(30);                                    /* the tracks' clips: CLIP */
        ok("Y1: on CLIP the view is the track's", C.mode == MODE_SESSION && C.spg == SP_CLIP && c_lo() == t);
        key_tap(WHITE[2]);
        ok("Y1: the tracks' clips: the key goes to Note Mode and puts the track's step 3, as before",
           C.mode == MODE_NOTE && m_step_notes(c_trk_clip(), ts + 2, idx) >= 1);
        fd_test_cmd(FC_STEP_CLEAR, t, P.t[t].clip_sel, ts + 2, 0), step(20);
        said("");
    }

    /* The keys among the returns (BETA-18-REVIEW-4, the design session's answer (1): KEEP; docs/M0-AUDIT.md 353): a layout's keyboard,
     * B11's scale keyboard and KEYS still play the chosen track's instrument among the returns, and write into no clip, a return's step
     * held on the Move or not (as 288 on the page); let go, the note ends on that track. A track shown: a layout key plays, and with the
     * Move's step held does what it did before. A guard: no code was changed for it */
    {
        static int16_t au[2 * 512];
        static fd_clip tc[FD_NT][FD_NCA], sc[3][FD_NC];
        const int was = C.trk;
        const uint8_t s3d[4] = {0x09, 0x90, N_STEP0 + 2, 100}, s3u[4] = {0x09, 0x80, N_STEP0 + 2, 0};
        int st = -1, i;
        for (i = 0; i < FD_NT && st < 0; i++)
            if (P.t[i].type == TY_SYNTH)
                st = i;
        ok("keys: a synth track to test with", st >= 0);
        if (st >= 0) {
#define K_KEEP() do { for (int t_ = 0; t_ < FD_NT; t_++) memcpy(tc[t_], P.t[t_].clip, sizeof tc[t_]); memcpy(sc, P.sclip, sizeof sc); } while (0)
#define K_SAME() (({ int s_ = 1; for (int t_ = 0; t_ < FD_NT; t_++) s_ &= !memcmp(tc[t_], P.t[t_].clip, sizeof tc[t_]); s_; }) && !memcmp(sc, P.sclip, sizeof sc))
            float on = 0, off = 0;
#define K_PLAY(k) do { ev(FM1_EV_KEY, k, 1, 100), step(20); for (int a_ = 0; a_ < 40; a_++) fd_audio(au, 512); on = d_meter(st); \
                       ev(FM1_EV_KEY, k, 0, 0), step(40); for (int a_ = 0; a_ < 600; a_++) fd_audio(au, 512); off = d_meter(st); } while (0)
            c_fm1_cmd(FC_TRACK_CHOOSE, -1, -1, st, 0, 0, 0), step(20);
            while (fm1_view() != FM1_V_STEPS)
                button(FM1_B_SEQ);
            if (C.mode != MODE_NOTE)
                mv(50, 127), step(30), mv(50, 0), step(30);
            ev(FM1_EV_BUTTON, FM1_B_SEL, 1, 0), step(400);                                  /* SEL held: the layout list; CHROMATIC */
            for (i = 0; i < 8 && !said("Chromatic"); i++)
                turn(FM1_E_SELECT, 1);
            ev(FM1_EV_BUTTON, FM1_B_SEL, 0, 0), step(20);
            said("");
            const int ts = C.spage[st] * 16;
            fd_test_cmd(FC_STEP_CLEAR, st, P.t[st].clip_sel, ts + 2, 0), step(20);
            /* (a) a track shown */
            K_KEEP();
            K_PLAY(BLACK[3]);
            ok("keys (a): a track shown, CHROMATIC on: a layout key plays the track and ends at its release, as before", on > 0.01f && off < 0.001f && K_SAME());
            fd_midi_in(s3d), step(400);                                                     /* the Move's step 3 held */
            K_KEEP();
            K_PLAY(BLACK[3]);
            fd_midi_in(s3u), step(40);
            const int wrote = !K_SAME();
            printf("     keys (a): with the Move's step 3 held, a layout key %s the track's clip\n", wrote ? "CHANGED" : "left");
            ok("keys (a): .. with the Move's step held: it sounds, and writes into no clip (as before: the FM-1's keys play, as the Move's pads with no step held)", on > 0.01f && off < 0.001f && !wrote);
            fd_test_cmd(FC_STEP_CLEAR, st, P.t[st].clip_sel, ts + 2, 0), step(20);
            /* (b) among the returns, return A's step held */
            mv(49, 127), mv(50, 127), step(30), mv(50, 0), step(30), mv(49, 0), step(320);     /* Shift + Note: the returns */
            ok("keys (b): among the returns, the synth behind", c_lo() == FD_NT && C.trk == st && C.mode == MODE_NOTE);
            const int k0 = c_lo_sel(FD_NT), b0 = C.spage[FD_NT] * 16;
            fd_test_cmd(FC_STEP_CLEAR, FD_NT, k0, b0 + 2, 0), step(20);
            fd_midi_in(s3d), step(400);                                                     /* return A's step 3 held on the Move */
            ok("keys (b): return A's step held", c_held_steps(0) >= 1);
            K_KEEP();
            K_PLAY(BLACK[3]);
            ok("keys (b): a layout key sounds on the chosen track, changes no clip, and ends there", on > 0.01f && off < 0.001f && K_SAME());
            fd_midi_in(s3u), step(40);
            button(FM1_B_SEL);                                                              /* the layout off .. */
            said("");
            ev(FM1_EV_KEY, BLACK[10], 1, 100), step(40), ev(FM1_EV_KEY, BLACK[10], 0, 0), step(40);     /* .. B11 clicked: the keys play the scale */
            ok("keys (b): B11 clicked: keys play", said("Keys play"));
            fd_midi_in(s3d), step(400);
            K_KEEP();
            K_PLAY(WHITE[4]);
            ok("keys (b): a B11 scale key sounds on the chosen track, changes no clip, and ends there", on > 0.01f && off < 0.001f && K_SAME());
            fd_midi_in(s3u), step(40);
            ev(FM1_EV_KEY, BLACK[10], 1, 100), step(40), ev(FM1_EV_KEY, BLACK[10], 0, 0), step(40);     /* B11 again: keys are steps */
            said("");
            while (fm1_view() != FM1_V_KEYS)
                button(FM1_B_HOME);
            fd_midi_in(s3d), step(400);
            K_KEEP();
            K_PLAY(WHITE[4]);
            ok("keys (b): KEYS: a key sounds on the chosen track, changes no clip, and ends there", on > 0.01f && off < 0.001f && K_SAME());
            fd_midi_in(s3u), step(40);
#undef K_KEEP
#undef K_SAME
#undef K_PLAY
            fd_test_cmd(FC_STEP_CLEAR, FD_NT, k0, b0 + 2, 0), step(20);
            mv(49, 127), mv(50, 127), step(30), mv(50, 0), step(30), mv(49, 0), step(320);     /* the tracks */
            while (fm1_view() != FM1_V_STEPS)
                button(FM1_B_SEQ);
            c_fm1_cmd(FC_TRACK_CHOOSE, -1, -1, was, 0, 0, 0), step(20);
            said("");
        }
    }

    /* BETA-18-REVIEW-4 Y6 (docs/M0-AUDIT.md 349): a white key is a step of the lane owner the FM-1 shows. On a tracks' mixer page (TRACK,
     * LEVEL, PAN, SEND A, SEND B, either bank) in Session Mode, and in Note Mode with the mixer up, that is the chosen track: the Move goes
     * to Note Mode on it with no click (the click there flips the bank, and the key would be the mixer's S1 or S2), and the step is put;
     * the bank, the arms, mutes and solos, the chosen track and every return's clip as they were. Note Mode with a track shown, and
     * Session Mode on CLIP: as before. And the look: among the returns STEPS shows LENGTH where it would show VEL (drawn only) */
    {
        const int t = C.trk;
        static fd_clip sx0[3][FD_NC];
        const uint8_t step12[4] = {0x09, 0x90, N_STEP0 + 11, 100}, step12u[4] = {0x09, 0x80, N_STEP0 + 11, 0};
        int i, pg, bank;
        if (C.sview)
            mv(49, 127), mv(50, 127), step(30), mv(50, 0), step(30), mv(49, 0), step(320);     /* (the tracks) */
        while (fm1_view() != FM1_V_STEPS)
            button(FM1_B_SEQ);
        if (C.mode != MODE_NOTE)
            mv(50, 127), step(30), mv(50, 0), step(30);
        int ts = C.spage[t] * 16;
        uint32_t mu = 0, so = 0;
        uint8_t arm = 0;
#define Y6_KEEP() do { mu = so = 0; for (i = 0; i < FD_NT; i++) mu |= (uint32_t)P.t[i].mute << i, so |= (uint32_t)P.t[i].solo << i; \
                       arm = P.arm; memcpy(sx0, P.sclip, sizeof sx0); } while (0)
#define Y6_SAME() (C.trk == t && P.arm == arm && !memcmp(sx0, P.sclip, sizeof sx0) && ({ uint32_t m2 = 0, s2 = 0; \
                       for (i = 0; i < FD_NT; i++) m2 |= (uint32_t)P.t[i].mute << i, s2 |= (uint32_t)P.t[i].solo << i; m2 == mu && s2 == so; }))
#define Y6_PUT_OK() (c_step_on(t, c_trk_clip(), ts + 2) && C.mixbank == 0 && C.mode == MODE_NOTE && !C.mixer && !C.sview && Y6_SAME())
        fd_test_cmd(FC_STEP_CLEAR, t, P.t[t].clip_sel, ts + 2, 0), step(20);
        Y6_KEEP();
        key_tap(WHITE[2]);                                                                  /* Note Mode, a track shown: as before */
        ok("Y6: Note Mode, a track shown: a white key puts the track's step 3, as before", Y6_PUT_OK());
        fd_test_cmd(FC_STEP_CLEAR, t, P.t[t].clip_sel, ts + 2, 0), step(20);
        mv(50, 127), step(30), mv(50, 0), step(30);                                         /* Session Mode on CLIP: as before */
        for (i = 0; i < 12 && C.spg != SP_CLIP; i++)
            mv(14, C.spg < SP_CLIP ? 1 : 127), step(30);
        Y6_KEEP();
        key_tap(WHITE[2]);
        ok("Y6: Session Mode on CLIP: Note Mode and the track's step 3, as before", Y6_PUT_OK());
        fd_test_cmd(FC_STEP_CLEAR, t, P.t[t].clip_sel, ts + 2, 0), step(20);
        int bad = 0, setup = 0;
        for (bank = 0; bank < 2; bank++)
            for (pg = SP_TRACK; pg <= SP_SB; pg++) {
                mv(50, 127), step(30), mv(50, 0), step(30);                                 /* the Move's mode: Session */
                for (i = 0; i < 12 && C.spg != pg; i++)
                    mv(14, C.spg < pg ? 1 : 127), step(30);                                 /* its wheel: the page */
                if (bank)
                    mv(50, 127), step(30), mv(50, 0), step(30);                             /* a quick click there: the returns' bank */
                setup += C.mode == MODE_SESSION && C.spg == pg && C.mixbank == bank && c_lo() == t;
                Y6_KEEP();
                said("");
                key_tap(WHITE[2]);
                if (!Y6_PUT_OK())
                    bad++, printf("     Y6: page %d bank %d: step %d, bank %d, mode %d, mixer %d, the rest %s\n", pg, bank,
                                  c_step_on(t, c_trk_clip(), ts + 2), C.mixbank, C.mode, C.mixer, Y6_SAME() ? "kept" : "CHANGED");
                fd_test_cmd(FC_STEP_CLEAR, t, P.t[t].clip_sel, ts + 2, 0), step(20);
            }
        ok("Y6: the Move set to Session Mode on each of the five tracks' mixer pages in each bank", setup == 10);
        ok("Y6: on each, a white key puts the chosen track's step 3, the Move in Note Mode, the bank the tracks', nothing else changed", !bad);
        mv(50, 127), step(30), mv(50, 0), step(30);                                         /* Session Mode on CLIP .. */
        for (i = 0; i < 12 && C.spg != SP_CLIP; i++)
            mv(14, C.spg < SP_CLIP ? 1 : 127), step(30);
        mv(49, 127), mv(50, 127), step(30), mv(50, 0), step(30), mv(49, 0), step(320);     /* .. among the returns (C.sview) .. */
        for (i = 0; i < 12 && C.spg != SP_LEVEL; i++)
            mv(14, C.spg < SP_LEVEL ? 1 : 127), step(30);                                   /* .. on the tracks' LEVEL */
        ok("Y6: set-up: Session Mode, the returns' view kept (C.sview), on LEVEL: the view the track's", C.mode == MODE_SESSION && C.sview && C.spg == SP_LEVEL && c_lo() == t);
        Y6_KEEP();
        key_tap(WHITE[2]);
        ok("Y6: .. a white key: the returns' view let go, the track's step 3, Note Mode", Y6_PUT_OK());
        fd_test_cmd(FC_STEP_CLEAR, t, P.t[t].clip_sel, ts + 2, 0), step(20);
        for (bank = 0; bank < 2; bank++) {
            mv(49, 127), step(20), fd_midi_in(step12), step(30), fd_midi_in(step12u), step(30), mv(49, 0), step(30);     /* Shift + step 12: the mixer */
            if (bank)
                mv(50, 127), step(30), mv(50, 0), step(30);
            ok(bank ? "Y6: set-up: Note Mode, the mixer up on LEVEL, the returns' bank" : "Y6: set-up: Note Mode, the mixer up on LEVEL (its steps the mixer's)",
               C.mode == MODE_NOTE && C.mixer && C.spg == SP_LEVEL && C.mixbank == bank && c_fad());
            Y6_KEEP();
            key_tap(WHITE[2]);
            ok("Y6: .. a white key: the mixer closed, the track's step 3, nothing else changed", Y6_PUT_OK());
            fd_test_cmd(FC_STEP_CLEAR, t, P.t[t].clip_sel, ts + 2, 0), step(20);
        }
#undef Y6_KEEP
#undef Y6_SAME
#undef Y6_PUT_OK
        /* the look: a track's STEPS lane as it was (VEL), return A's at rest LENGTH: a step on its length bar, a step off a foot line */
        uint32_t lab_vel = 0, lab_len = 0, lab_ret = 0, lab_back = 0;
#define Y6_LAB(h) do { h = 2166136261u; for (int y_ = 15; y_ < 23; y_++) for (int x_ = 84; x_ < 117; x_++) h = (h ^ (at(x_, y_) == RGB(0x9aa1b5))) * 16777619u; } while (0)
        if (P.t[t].type == TY_KIT)
            c_fm1_cmd(FC_NOTE_PUT, t, P.t[t].clip_sel, ts + 3, 36 + (P.t[t].pad_sel & (FD_NPAD - 1)), 100, 0);
        else
            c_fm1_cmd(FC_NOTE_PUT, t, P.t[t].clip_sel, ts + 3, 60, 100, 0);
        step(20);
        ev(FM1_EV_KEY, WHITE[3], 1, 100), step(400);                                        /* the track's step 4 held: STEP's bank */
        for (i = 0; i < 6; i++) {
            turn(FM1_E_SELECT, 1);
            if (said("STEP:"))
                break;
        }
        turn(FM1_E_K2, -1), turn(FM1_E_K2, 1);                                              /* LENGTH turned: its lane */
        ev(FM1_EV_KEY, WHITE[3], 0, 0), step(400);
        step(20);
        Y6_LAB(lab_len);
        ev(FM1_EV_KEY, WHITE[3], 1, 100), step(400);
        turn(FM1_E_K1, -1), turn(FM1_E_K1, 1);                                              /* VEL turned: its lane, remembered */
        ev(FM1_EV_KEY, WHITE[3], 0, 0), step(400);
        step(20);
        Y6_LAB(lab_vel);
        shot("26-steps-track-vel");
        static uint16_t track_pic[FM1_W * FM1_H];
        memcpy(track_pic, scr, sizeof track_pic);
        mv(49, 127), mv(50, 127), step(30), mv(50, 0), step(30), mv(49, 0), step(320);     /* Shift + Note: the returns */
        const int k0 = c_lo_sel(FD_NT), b0 = C.spage[FD_NT] * 16;
        fd_test_cmd(FC_STEP_CLEAR, FD_NT, k0, b0 + 3, 0), fd_test_cmd(FC_STEP_CLEAR, FD_NT, k0, b0 + 5, 0), step(20);
        key_tap(WHITE[3]);                                                                  /* return A's step 4 on, 6 off */
        step(20);
        Y6_LAB(lab_ret);
        ok("Y6: among the returns, at rest, STEPS says LENGTH where it would say VEL", c_lo() == FD_NT && lab_len != lab_vel && lab_ret == lab_len);
        ok("Y6: .. return A's step 4 on its length bar, step 6 off a line at the foot",
           c_step_on(FD_NT, &P.sclip[0][k0], b0 + 3) && at(4 + 3 * 7 + 2, 70) == RGB(0x4bd26b) && at(4 + 5 * 7 + 2, 70) == RGB(0x3a4256));
        shot("27-steps-return-length");
        fd_test_cmd(FC_STEP_CLEAR, FD_NT, k0, b0 + 3, 0), step(20);
        mv(49, 127), mv(50, 127), step(30), mv(50, 0), step(30), mv(49, 0), step(320);     /* the tracks */
        step(20);
        Y6_LAB(lab_back);
        ok("Y6: back on the track: VEL again, the page dot for dot as before", c_lo() == t && lab_back == lab_vel && !memcmp(track_pic, scr, sizeof track_pic));
#undef Y6_LAB
        fd_test_cmd(FC_STEP_CLEAR, t, P.t[t].clip_sel, ts + 3, 0), step(20);
        said("");
    }

    /* BETA-18-REVIEW-4 Y7 (docs/M0-AUDIT.md 354): among the returns TRACK draws a return's EQ 8 as a track's: its whole curve in the well,
     * from the picture the Move draws on that return's page; it moves when a band's gain changes. A track's EQ 8 well as before (shot
     * 28-track-eq8, the same file as on the tree before) */
    {
        const int was = C.trk;
        static uint8_t tw[110 * 28], rw[110 * 28], rw2[110 * 28];
        int ch[NCHAIN], i, slot = -1, added = 0, t = -1;
        for (int q = 0; q < FD_NT && t < 0; q++)                                            /* a track with a free place */
            for (i = 0; i < FD_NINS && t < 0; i++)
                if (P.t[q].type != TY_AUDIO && !P.t[q].ins[i])
                    t = q;
        if (t >= 0)
            c_fm1_cmd(FC_TRACK_CHOOSE, -1, -1, t, 0, 0, 0), step(20);
#define WELL_BITS(b) do { for (int y_ = 0; y_ < 28; y_++) for (int x_ = 0; x_ < 110; x_++) b[y_ * 110 + x_] = at(5 + x_, 26 + y_) != RGB(0x0b0d13); } while (0)
        if (C.sview)
            mv(49, 127), mv(50, 127), step(30), mv(50, 0), step(30), mv(49, 0), step(320);     /* (the tracks) */
        if (C.mode != MODE_NOTE)
            mv(50, 127), step(30), mv(50, 0), step(30);
        while (fm1_view() != FM1_V_TRACK)
            button(FM1_B_HOME);
        for (i = 0; t >= 0 && i < FD_NINS && slot < 0; i++)
            if (!P.t[t].ins[i])
                slot = i;
        ok("Y7: a free place on the track for an EQ 8", slot >= 0);
        if (slot >= 0) {
            fd_test_cmd(FC_INSERT_ADD, t, -1, -1, IN_EQ8), step(20), added = 1;
            const int n = c_chain(t, ch);
            for (i = 0; i < n; i++)
                if (DV_INS_SLOT(ch[i]) == slot)
                    C.dev[t] = ch[i], C.indev[t] = 0;
            step(1600);
            shot("28-track-eq8");
            WELL_BITS(tw);
            int lit = 0;
            for (i = 0; i < 110 * 28; i++)
                lit += tw[i];
            ok("Y7: a track's EQ 8: its curve in the well, as before", P.t[t].ins[slot] == IN_EQ8 && lit > 50);
            const int ne0 = m_sx_n(&P, 0);
            c_fm1_cmd(FC_STRIP_FX, -1, -1, 0, 0, IN_EQ8, 0), step(20);                       /* EQ 8 on return A, its values as the track's */
            {
                static int16_t au[2 * 512];
                for (i = 0; i < 100; i++)                                                   /* (its state is made by the engine's jobs, which run with the sound) */
                    fd_audio(au, 512);
            }
            const int pe = m_sx_n(&P, 0) - 1;
            mv(49, 127), mv(50, 127), step(30), mv(50, 0), step(30), mv(49, 0), step(320);     /* Shift + Note: the returns */
            ev(FM1_EV_KEY, BLACK[pe], 1, 100), step(20), ev(FM1_EV_KEY, BLACK[pe], 0, 0), step(40);     /* its black key: EQ 8 chosen */
            step(1600);
            ok("Y7: among the returns, return A's EQ 8 chosen", m_sx_n(&P, 0) == ne0 + 1 && m_sx_kind(&P, 0, pe) == IN_EQ8 && c_lo() == FD_NT && C.sxsel[0] == pe + 1);
            shot("29-track-return-eq8");
            WELL_BITS(rw);
            ok("Y7: return A's EQ 8 draws its curve in the well: the same dots as the track's EQ 8 with the same values", !memcmp(tw, rw, sizeof tw));
            for (i = 0; i < 12; i++)
                mv(CC_KNOB1, 1), step(20);                                                     /* the Move's knob 1 on its page: BAND, to band 3 (a bell) */
            const float gv0 = x_ins_now(FD_PT_STRIP(0), pe)[10];
            for (i = 0; i < 4; i++)
                mv(CC_KNOB1 + 4, 20), step(20);                                               /* its knob 5: that band's GAIN, up */
            {
                static int16_t au[2 * 512];
                for (i = 0; i < 100; i++)
                    fd_audio(au, 512);
            }
            step(1600);
            printf("     Y7: band 3's gain %.3f, after the Move's knob 5 %.3f\n", gv0, x_ins_now(FD_PT_STRIP(0), pe)[10]);
            WELL_BITS(rw2);
            shot("30-track-return-eq8-gain");
            ok("Y7: .. a band's gain turned: the curve moves", memcmp(rw, rw2, sizeof rw) != 0);
            c_fm1_cmd(FC_STRIP_FX, -1, -1, 0, 1, pe, 0), step(20);                          /* (taken out again) */
            mv(49, 127), mv(50, 127), step(30), mv(50, 0), step(30), mv(49, 0), step(320);     /* the tracks */
        }
        if (added)
            fd_test_cmd(FC_INSERT_SET, t, -1, slot, 0), step(20);
        c_fm1_cmd(FC_TRACK_CHOOSE, -1, -1, was, 0, 0, 0), step(20);
#undef WELL_BITS
        said("");
    }

    /* Y3 (340): B11 held + a white key, a kit behind return A: the picture shows no pads, and the press is refused in the Move's words,
     * the kit's pad as it was. A kit shown: B11 + a white key picks its pad, as before */
    {
        const int was = C.trk;
        int kt = -1;
        for (int i = 0; i < FD_NT && kt < 0; i++)
            if (P.t[i].type == TY_KIT)
                kt = i;
        ok("Y3: a kit track to test with", kt >= 0);
        if (kt >= 0) {
            c_fm1_cmd(FC_TRACK_CHOOSE, -1, -1, kt, 0, 0, 0), step(20);
            while (fm1_view() != FM1_V_STEPS)
                button(FM1_B_SEQ);
            const int ps = P.t[kt].pad_sel, w = (ps & 15) == 5 ? 6 : 5;
            mv(49, 127), mv(50, 127), step(30), mv(50, 0), step(30), mv(49, 0), step(320);     /* Shift + Note: the returns */
            ok("Y3: among the returns, the kit behind", c_lo() == FD_NT && C.trk == kt);
            said("");
            ev(FM1_EV_KEY, BLACK[10], 1, 100), step(20);                                    /* B11 held */
            key_tap(WHITE[w]);
            ev(FM1_EV_KEY, BLACK[10], 0, 0), step(40);
            ok("Y3: B11 + a white key among the returns: refused, NO PADS; the kit's pad as it was", P.t[kt].pad_sel == ps && said("NO PADS"));
            mv(49, 127), mv(50, 127), step(30), mv(50, 0), step(30), mv(49, 0), step(320);     /* the tracks */
            ev(FM1_EV_KEY, BLACK[10], 1, 100), step(20);
            key_tap(WHITE[w]);
            ev(FM1_EV_KEY, BLACK[10], 0, 0), step(40);
            ok("Y3: the kit shown: B11 + a white key picks its pad, as before", (P.t[kt].pad_sel & (FD_NPAD - 1)) == (ps & 16) + w);
            c_fm1_cmd(FC_PAD_SELECT, kt, -1, ps & (FD_NPAD - 1), 0, 0, 0);
            c_fm1_cmd(FC_TRACK_CHOOSE, -1, -1, was, 0, 0, 0), step(20);
            said("");
        }
    }

    /* Y4 (340): a black key held in STEPS plays the track's note; the view goes to the returns while it is held; let go, the note ends
     * on the track it began on (its meter falls silent). The same with no switch, as before */
    {
        static int16_t au[2 * 512];
        const int was = C.trk;
        int st = -1;
        for (int i = 0; i < FD_NT && st < 0; i++)
            if (P.t[i].type == TY_SYNTH)
                st = i;
        ok("Y4: a synth track to test with", st >= 0);
        if (st >= 0) {
            c_fm1_cmd(FC_TRACK_CHOOSE, -1, -1, st, 0, 0, 0), step(20);
            while (fm1_view() != FM1_V_STEPS)
                button(FM1_B_SEQ);
            for (int side = 0; side < 2; side++) {
                ev(FM1_EV_KEY, BLACK[0], 1, 100), step(20);                                 /* B1: a note of the scale, held */
                for (int i = 0; i < 40; i++)
                    fd_audio(au, 512);
                const float on = d_meter(st);
                if (side == 0)
                    mv(49, 127), mv(50, 127), step(30), mv(50, 0), step(30), mv(49, 0), step(320);     /* the returns, the key still held */
                const int there = c_lo();
                ev(FM1_EV_KEY, BLACK[0], 0, 0), step(40);
                for (int i = 0; i < 600; i++)
                    fd_audio(au, 512);
                if (side == 0) {
                    ok("Y4: held across the switch to the returns: it sounded, and let go there it ends", on > 0.01f && there == FD_NT && d_meter(st) < 0.001f);
                    mv(49, 127), mv(50, 127), step(30), mv(50, 0), step(30), mv(49, 0), step(320);     /* the tracks */
                } else
                    ok("Y4: the track shown throughout: let go, it ends, as before", on > 0.01f && there == st && d_meter(st) < 0.001f);
            }
            c_fm1_cmd(FC_TRACK_CHOOSE, -1, -1, was, 0, 0, 0), step(20);
            said("");
        }
    }

    /* Y2 (341): TRACK among the returns names and acts on return A's own effects, never the hidden track's device: its colour in the top
     * bar, its effects as the black keys, said by their names; K1 turns return A's effect's value; F2 + a key asks for and takes out
     * return A's effect named; F1 + a key copies it. A track shown: its own device, as before */
    {
        const int t = C.trk, ne0 = m_sx_n(&P, 0);
        while (fm1_view() != FM1_V_TRACK)
            button(FM1_B_HOME);
        c_fm1_cmd(FC_STRIP_FX, -1, -1, 0, 0, IN_LOFI, 0), c_fm1_cmd(FC_STRIP_FX, -1, -1, 0, 0, IN_DRIVE, 0), step(20);     /* two effects on return A */
        const int ne = m_sx_n(&P, 0), pa = ne - 2, pb = ne - 1;
        ok("Y2: return A holds the two effects put on it", ne == ne0 + 2 && m_sx_kind(&P, 0, pa) == IN_LOFI && m_sx_kind(&P, 0, pb) == IN_DRIVE);
        mv(49, 127), mv(50, 127), step(30), mv(50, 0), step(30), mv(49, 0), step(320);     /* Shift + Note: the returns */
        ok("Y2: among the returns, TRACK is return A's", c_lo() == FD_NT && fm1_view() == FM1_V_TRACK);
        said("");
        ev(FM1_EV_KEY, BLACK[pb], 1, 100), step(20), ev(FM1_EV_KEY, BLACK[pb], 0, 0), step(40);
        ok("Y2: its black key chooses return A's DRIVE, said by its name", C.sxsel[0] == pb + 1 && said(m_sx_dev(&P, 0, pb)->say));
        step(20);
        ok("Y2: the top bar's square in return A's colour", at(2, 5) == RGB(0x7aa5d8));
        ok("Y2: the keys are return A's effects: DRIVE's lit, LOFI's dim",
           led[FM1_NB + BLACK[pb]] == FM1_LED_LIT && led[FM1_NB + BLACK[pa]] == FM1_LED_DIM);
        shot("24-track-return");
        {
            fd_target g;
            const int got = c_target(0, &g);
            const float v0 = got ? c_target_get(&g) : 0;
            turn(FM1_E_K1, 6), turn(FM1_E_K1, -2), step(20);
            ok("Y2: K1 turns return A's DRIVE's first value", got && g.dv == m_sx_dv(&P, 0, pb) && c_target_get(&g) != v0);
        }
        said("");
        ev(FM1_EV_BUTTON, FM1_B_OCTUP, 1, 0), step(20);                                    /* F2 held: LOFI's key, twice */
        ev(FM1_EV_KEY, BLACK[pa], 1, 100), step(20), ev(FM1_EV_KEY, BLACK[pa], 0, 0), step(20);
        ok("Y2: F2 + a key: asks for return A's LOFI by its name, nothing gone yet", said(m_sx_dev(&P, 0, pa)->say) && m_sx_n(&P, 0) == ne);
        ev(FM1_EV_KEY, BLACK[pa], 1, 100), step(20), ev(FM1_EV_KEY, BLACK[pa], 0, 0), step(20);
        ev(FM1_EV_BUTTON, FM1_B_OCTUP, 0, 0), step(40);
        ok("Y2: .. again: return A's LOFI taken out, its DRIVE kept", m_sx_n(&P, 0) == ne - 1 && m_sx_kind(&P, 0, ne - 2) == IN_DRIVE);
        said("");
        ev(FM1_EV_BUTTON, FM1_B_OCTDN, 1, 0), step(20);                                    /* F1 held: DRIVE's key */
        ev(FM1_EV_KEY, BLACK[ne - 2], 1, 100), step(20), ev(FM1_EV_KEY, BLACK[ne - 2], 0, 0), step(20);
        ev(FM1_EV_BUTTON, FM1_B_OCTDN, 0, 0), step(40);
        ok("Y2: F1 + a key: return A's DRIVE copied", said("copied") && C.dcb && C.dcb_what == IN_DRIVE);
        mv(49, 127), mv(50, 127), step(30), mv(50, 0), step(30), mv(49, 0), step(320);     /* the tracks */
        said("");
        ev(FM1_EV_KEY, BLACK[0], 1, 100), step(20), ev(FM1_EV_KEY, BLACK[0], 0, 0), step(40);
        step(20);
        ok("Y2: a track shown: its first key its own device, said by its name, in its colour",
           c_lo() == t && said(dev_of(t, C.dev[t])->say) && at(2, 5) != RGB(0x7aa5d8));
        while (m_sx_n(&P, 0) > ne0)
            c_fm1_cmd(FC_STRIP_FX, -1, -1, 0, 1, m_sx_n(&P, 0) - 1, 0), step(10);
        said("");
    }

    /* Y5 (342): among the returns STEPS draws no VEL bars (a return's step has no velocity: a line at the foot, as a track's step with no
     * value); a refused NOTES knob leaves the lane shown as it was; TRANSPORT's chip is whose clip SWING is. A track shown: as before */
    {
        const int t = C.trk, ts = C.spage[t] * 16;
        int i;
        while (fm1_view() != FM1_V_STEPS)
            button(FM1_B_SEQ);
        if (P.t[t].type == TY_KIT)
            c_fm1_cmd(FC_NOTE_PUT, t, P.t[t].clip_sel, ts + 3, 36 + (P.t[t].pad_sel & (FD_NPAD - 1)), 100, 0);
        else
            c_fm1_cmd(FC_NOTE_PUT, t, P.t[t].clip_sel, ts + 3, 60, 100, 0);
        step(20);
        ev(FM1_EV_KEY, WHITE[3], 1, 100), step(400);                                        /* the track's step 4 held: STEP's K1, velocity */
        for (i = 0; i < 6; i++) {
            turn(FM1_E_SELECT, 1);
            if (said("STEP:"))
                break;
        }
        turn(FM1_E_K1, -1), turn(FM1_E_K1, 1);
        ev(FM1_EV_KEY, WHITE[3], 0, 0), step(400);
        step(20);
        ok("Y5: a track: its step 4's VEL bar drawn, as before", at(4 + 3 * 7 + 2, 60) != RGB(0x0b0d13));
        mv(49, 127), mv(50, 127), step(30), mv(50, 0), step(30), mv(49, 0), step(320);     /* Shift + Note: the returns */
        const int k0 = c_lo_sel(FD_NT), b0 = C.spage[FD_NT] * 16;
        fd_test_cmd(FC_STEP_CLEAR, FD_NT, k0, b0 + 3, 0), step(20);
        key_tap(WHITE[3]);                                                                  /* return A's step 4 */
        step(20);
        ok("Y5: among the returns the VEL lane draws no bar: return A's step 4 a line at the foot",
           c_lo() == FD_NT && c_step_on(FD_NT, &P.sclip[0][k0], b0 + 3) && at(4 + 3 * 7 + 2, 60) == RGB(0x0b0d13) && at(4 + 3 * 7 + 2, 70) != RGB(0x0b0d13));
        shot("25-steps-return-vel");
        ev(FM1_EV_KEY, WHITE[3], 1, 100), step(400);                                        /* held: TRIG's K1, its chance, a lane it has */
        for (i = 0; i < 6; i++) {
            turn(FM1_E_SELECT, 1);
            if (said("TRIG:"))
                break;
        }
        turn(FM1_E_K1, -10);
        ev(FM1_EV_KEY, WHITE[3], 0, 0), step(400);
        step(20);
        int lab0 = 0, lab1 = 0, x, y;
        for (y = 15; y < 23; y++)
            for (x = 84; x < 117; x++)
                lab0 += at(x, y) == RGB(0x9aa1b5);
        const int bar0 = at(4 + 3 * 7 + 2, 66) != RGB(0x0b0d13);
        for (i = 0; i < 6; i++) {
            turn(FM1_E_SELECT, 1);
            if (said("NOTES"))
                break;
        }
        said("");
        turn(FM1_E_K1, 1);
        step(20);
        for (y = 15; y < 23; y++)
            for (x = 84; x < 117; x++)
                lab1 += at(x, y) == RGB(0x9aa1b5);
        ok("Y5: NOTES' knob among the returns: refused, and the lane shown as it was (its name, return A's chance bar)",
           said("NO NOTE") && lab0 > 0 && lab1 == lab0 && bar0 && at(4 + 3 * 7 + 2, 66) != RGB(0x0b0d13));
        button(FM1_B_ARP);
        step(20);
        ok("Y5: TRANSPORT among the returns: return A's chip", fm1_view() == FM1_V_TRANSPORT && at(2, 5) == RGB(0x7aa5d8));
        mv(49, 127), mv(50, 127), step(30), mv(50, 0), step(30), mv(49, 0), step(320);     /* the tracks */
        step(20);
        ok("Y5: TRANSPORT with a track shown: the track's chip, as before", c_lo() == t && at(2, 5) != RGB(0x7aa5d8));
        fd_test_cmd(FC_STEP_CLEAR, FD_NT, k0, b0 + 3, 0), fd_test_cmd(FC_STEP_CLEAR, t, P.t[t].clip_sel, ts + 3, 0), step(20);
        button(FM1_B_HOME);
        said("");
    }

    /* F1 (the fifth read, docs/M0-AUDIT.md 370; narrowed by the design session): a turn of K1-K8 changes a value and never changes the Move's mode,
     * page, bank or mixer; ALGORITHM and SELECT keep walking (on a tracks' mixer page ALGORITHM is the Move's wheel, its pages; SELECT the two
     * halves, then the next page by the wheel), but no turn shuts the mixer, changes the mode or flips the bank. Ordinary first: a track shown in
     * Note Mode, no mixer: K2 turns the device's knob 2. Then the mixer up on LEVEL in Note Mode: K2 lowers track 2's level, the mixer stays up;
     * ALGORITHM one click: PAN, and K2 then turns track 2's pan; SELECT: the halves, then the next page; ALGORITHM walked to each end of the
     * mixer's pages and back, as the Move's own wheel walks them; Session Mode on LEVEL in each bank: K2 the value it shows */
    {
        const uint8_t step12[4] = {0x09, 0x90, N_STEP0 + 11, 100}, step12u[4] = {0x09, 0x80, N_STEP0 + 11, 0};
        int i, bank;
        fd_target g;
        if (C.sview)
            mv(49, 127), mv(50, 127), step(30), mv(50, 0), step(30), mv(49, 0), step(320);     /* (the tracks) */
        while (fm1_view() != FM1_V_TRACK)
            button(FM1_B_HOME);
        if (C.mode != MODE_NOTE)
            mv(50, 127), step(30), mv(50, 0), step(30);
        step(20);
        const int f1_at[7] = {C.mode, C.mixer, C.spg, C.mixbank, C.sview, C.trk, fm1_view()};     /* (where the block began: it ends there, the sixth review) */
        {
            const int has = track_knob_peek(1, &g);
            const float v0 = has && g.p ? dev_get(g.track, g.dv, g.p->id) : 0;
            turn(FM1_E_K1 + 1, 3), step(20);
            const float v1 = has && g.p ? dev_get(g.track, g.dv, g.p->id) : 0;
            ok("F1: a track shown, Note Mode, no mixer: K2 turns the device's knob 2, the Move stays in Note Mode", has && g.dv != DV_MIX && v1 != v0 && C.mode == MODE_NOTE && !C.mixer);
        }
#define F1_MIX() (mv(49, 127), step(20), fd_midi_in(step12), step(30), fd_midi_in(step12u), step(30), mv(49, 0), step(30))
        F1_MIX();                                                                           /* Shift + step 12: the mixer */
        {
            const int up = C.mode == MODE_NOTE && C.mixer && C.spg == SP_LEVEL && C.mixbank == 0;
            const float l0 = dev_get(1, DV_MIX, MX_LEVEL);
            turn(FM1_E_K1 + 1, -3), step(20);
            const float l1 = dev_get(1, DV_MIX, MX_LEVEL);
            ok("F1: set-up: Note Mode, the mixer up on LEVEL", up);
            ok("F1: .. K2 turns track 2's level; the mixer stays up, the bank and the mode kept", l1 < l0 && C.mixer && C.mode == MODE_NOTE && C.spg == SP_LEVEL && C.mixbank == 0);
            turn(FM1_E_ALGO, 1), step(20);
            const float p0 = dev_get(1, DV_MIX, MX_PAN);
            turn(FM1_E_K1 + 1, 3), step(20);
            ok("F1: .. ALGORITHM one click: PAN, the mixer up, the mode and bank kept; K2 then turns track 2's pan",
               C.spg == SP_PAN && C.mixer && C.mode == MODE_NOTE && C.mixbank == 0 && dev_get(1, DV_MIX, MX_PAN) != p0);
            turn(FM1_E_ALGO, -1), step(20);                                                 /* (LEVEL again) */
            said("");
            int pgs[4];
            for (i = 0; i < 4; i++)
                turn(FM1_E_SELECT, 1), step(20), pgs[i] = C.spg;
            for (i = 0; i < 4; i++)
                turn(FM1_E_SELECT, -1), step(20);
            ok("F1: .. SELECT walks LEVEL's halves, then the next page by the wheel; and back; the mixer up, the mode and bank kept",
               pgs[0] == SP_LEVEL && pgs[1] == SP_PAN && C.spg == SP_LEVEL && C.mixer && C.mode == MODE_NOTE && C.mixbank == 0);
            /* each end of the mixer's pages: the Move's own wheel first, then ALGORITHM, from LEVEL the same number of clicks each way */
            int mv_end[2], fm_end[2], fm_ok = 1;
            for (int e = 0; e < 2; e++) {
                for (i = 0; i < 12; i++)
                    mv(14, e ? 127 : 1), step(30);
                mv_end[e] = C.spg + 100 * C.mixer + 1000 * C.mode + 10000 * C.mixbank;
                for (i = 0; i < 12 && C.spg != SP_LEVEL; i++)
                    mv(14, C.spg < SP_LEVEL ? 1 : 127), step(30);
                for (i = 0; i < 12; i++) {
                    turn(FM1_E_ALGO, e ? -1 : 1), step(30);
                    fm_ok &= C.mixer && C.mode == MODE_NOTE && C.mixbank == 0;
                }
                fm_end[e] = C.spg + 100 * C.mixer + 1000 * C.mode + 10000 * C.mixbank;
                for (i = 0; i < 12 && C.spg != SP_LEVEL; i++)
                    mv(14, C.spg < SP_LEVEL ? 1 : 127), step(30);
            }
            printf("     F1: the ends, twelve clicks each way from LEVEL: the Move's wheel %d / %d, ALGORITHM %d / %d (page + 100 mixer + 1000 mode + 10000 bank;\n"
                   "         from RETURN A's page on, ALGORITHM walks the return's chain, Y2's rule among the returns: reported, not changed)\n", mv_end[0], mv_end[1], fm_end[0], fm_end[1]);
            ok("F1: .. ALGORITHM walked to each end of the mixer's pages: never the mixer shut, the mode or the bank changed; the back end where the Move's wheel ends",
               fm_ok && mv_end[1] == fm_end[1]);
            F1_MIX();                                                                       /* the mixer shut again */
        }
        int bad = 0;
        for (bank = 0; bank < 2; bank++) {
            mv(50, 127), step(30), mv(50, 0), step(30);                                     /* Session Mode .. */
            for (i = 0; i < 12 && C.spg != SP_LEVEL; i++)
                mv(14, C.spg < SP_LEVEL ? 1 : 127), step(30);                               /* .. on LEVEL */
            if (bank)
                mv(50, 127), step(30), mv(50, 0), step(30);                                 /* the returns' bank */
            const int setup = C.mode == MODE_SESSION && C.spg == SP_LEVEL && C.mixbank == bank, has = track_knob_peek(1, &g);
            const float l0 = has && g.p ? dev_get(g.track, g.dv, g.p->id) : 0;
            turn(FM1_E_K1 + 1, -3), step(20);
            const float l1 = has && g.p ? dev_get(g.track, g.dv, g.p->id) : 0;
            const int kept = C.mode == MODE_SESSION && C.spg == SP_LEVEL && C.mixbank == bank;
            turn(FM1_E_ALGO, 1), turn(FM1_E_SELECT, 1), turn(FM1_E_SELECT, 1), step(20);
            if (!setup || !has || (g.dv != DV_MIX && (g.dv < DV_SMIX0 || g.dv > DV_SMIX0 + 2)) || l1 == l0 || !kept || C.mode != MODE_SESSION || C.mixbank != bank)
                bad++, printf("     F1: Session Mode, LEVEL, bank %d: set up %d, K2 on %d %d, %.3f to %.3f, kept %d, after the walks mode %d bank %d\n", bank, setup, has ? g.track : -1, has ? g.dv : -1, (double)l0, (double)l1, kept, C.mode, C.mixbank);
            for (i = 0; i < 12 && C.spg != SP_CLIP; i++)
                mv(14, C.spg < SP_CLIP ? 1 : 127), step(30);                                /* (to CLIP first: on a mixer page the click flips the bank) */
            mv(50, 127), step(30), mv(50, 0), step(30);                                     /* Note Mode, the tracks' bank */
        }
        ok("F1: Session Mode on LEVEL, either bank: K2 turns the mixer value it shows, the page kept; ALGORITHM and SELECT keep the mode and the bank", !bad);
        if (C.mode != MODE_NOTE)
            mv(50, 127), step(30), mv(50, 0), step(30);
        if (C.spg != f1_at[2])
            F1_MIX(), F1_MIX();                                                             /* (the mixer opened and shut: its page LEVEL, as it began) */
#undef F1_MIX
        {
            const int f1_end[7] = {C.mode, C.mixer, C.spg, C.mixbank, C.sview, C.trk, fm1_view()};
            printf("     F1: began mode %d mixer %d page %d bank %d returns %d track %d view %d; ended %d %d %d %d %d %d %d\n", f1_at[0], f1_at[1], f1_at[2], f1_at[3],
                   f1_at[4], f1_at[5], f1_at[6], f1_end[0], f1_end[1], f1_end[2], f1_end[3], f1_end[4], f1_end[5], f1_end[6]);
            ok("F1: the block ends where it began (the Move's mode, mixer, page, bank, the returns' view, the track, the FM-1's view)", !memcmp(f1_at, f1_end, sizeof f1_at));
        }
        said("");
    }

    /* F2 (the fifth read, docs/M0-AUDIT.md 371): a key let go always clears what its press set, though key + SELECT moved its device along
     * the chain. Ordinary first: a key held, K4: its power; let go, K4 is a knob again. Then among the returns: return A's LOFI's key held,
     * SELECT moves it after DRIVE, the key let go: K4 then leaves its power alone. The same on a track: its effect's key held, SELECT, let go */
    {
        const int t = C.trk, ne0 = m_sx_n(&P, 0);
        while (fm1_view() != FM1_V_TRACK)
            button(FM1_B_HOME);
        fd_test_cmd(FC_INSERT_ADD, t, -1, -1, 1), fd_test_cmd(FC_INSERT_ADD, t, -1, -1, 2), step(20);
        int k1 = -1, kn = 0;
        for (int b = 0; b < 10; b++)
            if (led[FM1_NB + BLACK[b]] == FM1_LED_LIT || led[FM1_NB + BLACK[b]] == FM1_LED_DIM)
                kn = b + 1;
        k1 = kn >= 3 ? kn - 2 : -1;                                                        /* the first of the two effects put on (the last two keys) */
        ev(FM1_EV_KEY, BLACK[k1], 1, 100), step(20);
        const int dva = C.dev[t], offa = c_dev_off(t, dva);
        turn(FM1_E_K4, 1);
        const int toggled = c_dev_off(t, dva) != offa;
        turn(FM1_E_K4, 1);
        ev(FM1_EV_KEY, BLACK[k1], 0, 0), step(40);
        turn(FM1_E_K4, 1), step(20);
        ok("F2: a track's effect key held: K4 its power; let go, K4 leaves its power alone", k1 >= 0 && toggled && c_dev_off(t, dva) == offa);
        ev(FM1_EV_KEY, BLACK[k1], 1, 100), step(20);
        turn(FM1_E_SELECT, 1), step(20);                                                    /* .. moved along the chain while held */
        if (C.dev[t] == dva)
            turn(FM1_E_SELECT, -1), step(20);                                               /* (the last in its chain: the other way) */
        const int dvm = C.dev[t], offm = c_dev_off(t, dvm);
        ev(FM1_EV_KEY, BLACK[k1], 0, 0), step(40);
        turn(FM1_E_K4, 1), step(20);
        ok("F2: a track's effect moved by its key + SELECT, the key let go: K4 leaves its power alone", dvm != dva && c_dev_off(t, dvm) == offm);
        c_fm1_cmd(FC_STRIP_FX, -1, -1, 0, 0, IN_LOFI, 0), c_fm1_cmd(FC_STRIP_FX, -1, -1, 0, 0, IN_DRIVE, 0), step(20);
        const int ne = m_sx_n(&P, 0), pa = ne - 2, pb = ne - 1;
        mv(49, 127), mv(50, 127), step(30), mv(50, 0), step(30), mv(49, 0), step(320);     /* Shift + Note: the returns */
        ev(FM1_EV_KEY, BLACK[pa], 1, 100), step(20);
        turn(FM1_E_SELECT, 1), step(20);                                                    /* LOFI moved after DRIVE while its key is held */
        const int moved = m_sx_kind(&P, 0, pb) == IN_LOFI, off0 = m_sx_off(&P, 0, pb);
        ev(FM1_EV_KEY, BLACK[pa], 0, 0), step(40);
        turn(FM1_E_K4, 1), step(20);
        ok("F2: among the returns, LOFI moved by its key + SELECT, the key let go: K4 leaves its power alone", c_lo() == FD_NT && moved && m_sx_off(&P, 0, pb) == off0);
        mv(49, 127), mv(50, 127), step(30), mv(50, 0), step(30), mv(49, 0), step(320);     /* the tracks */
        while (m_sx_n(&P, 0) > ne0)
            c_fm1_cmd(FC_STRIP_FX, -1, -1, 0, 1, m_sx_n(&P, 0) - 1, 0), step(10);
        said("");
    }

    /* F3 (the fifth read, docs/M0-AUDIT.md 372): a white key that sent a step's press always sends that step's release, whatever is shown at
     * the release. Ordinary first: held and let go in TRACK: the Move's step let go. Then held in TRACK, the view changed (HOME to KEYS; SAVE to
     * BROWSE) and let go: the Move holds no step. (B11 clicked with a step held resets that step's locks and does not flip the keys: no case) */
    {
        const int t = C.trk;
        while (fm1_view() != FM1_V_TRACK)
            button(FM1_B_HOME);
        if (C.mode != MODE_NOTE)
            mv(50, 127), step(30), mv(50, 0), step(30);
        const int ts = C.spage[t] * 16;
        int held, bad = 0;
        ev(FM1_EV_KEY, WHITE[4], 1, 100), step(100);
        held = c_held_steps(0);
        ev(FM1_EV_KEY, WHITE[4], 0, 0), step(100);
        ok("F3: a white key held in TRACK: the Move's step held; let go there: let go", held == 1 && c_held_steps(0) == 0);
        int br_open = 0, br_on0 = -1, br_on1 = -2;
        for (int v = 0; v < 2; v++) {
            while (fm1_view() != FM1_V_TRACK)
                button(FM1_B_HOME);
            step(400);
            const int on0 = c_step_on(t, &P.t[t].clip[P.t[t].clip_sel], ts + 4);
            ev(FM1_EV_KEY, WHITE[4], 1, 100), step(100);
            held = c_held_steps(0);
            if (v == 0)
                button(FM1_B_HOME);                                                         /* TRACK to KEYS */
            else
                button(FM1_B_SAVE), br_open = C.ov != 0;                                    /* to BROWSE */
            ev(FM1_EV_KEY, WHITE[4], 0, 0), step(100);
            if (held != 1 || c_held_steps(0) != 0)
                bad++, printf("     F3: view change %d: held %d, after the release %d held\n", v, held, c_held_steps(0));
            if (C.ov)
                mv(51, 127), step(20), mv(51, 0), step(20);                                 /* (Back: the list shut) */
            if (v == 1)
                br_on0 = on0, br_on1 = c_step_on(t, &P.t[t].clip[P.t[t].clip_sel], ts + 4);
        }
        ok("F3: held in TRACK, SAVE: BROWSE's list opened, the step let go and not toggled (412)", br_open && br_on1 == br_on0);
        ok("F3: held in TRACK, the view changed (KEYS, BROWSE), let go: the Move holds no step", !bad);
        while (fm1_view() != FM1_V_TRACK)
            button(FM1_B_HOME);
        fd_test_cmd(FC_STEP_CLEAR, t, P.t[t].clip_sel, ts + 4, 0), step(20);
        said("");
    }

    /* F4 (the fifth read, docs/M0-AUDIT.md 373): a return's effect key pressed while the Move only marks it (C.sxin 1) goes into its pages, as a
     * first press does; only a press when already inside (2) steps to its next page. Ordinary first: the key of an effect not chosen: inside,
     * its page kept. Then the effect moved by its key + SELECT, and one marked by ALGORITHM (each C.sxin 1): its key: inside at the page it had */
    {
        const int ne0 = m_sx_n(&P, 0);
        while (fm1_view() != FM1_V_TRACK)
            button(FM1_B_HOME);
        c_fm1_cmd(FC_STRIP_FX, -1, -1, 0, 0, IN_LOFI, 0), c_fm1_cmd(FC_STRIP_FX, -1, -1, 0, 0, IN_DRIVE, 0), step(20);
        const int ne = m_sx_n(&P, 0), pa = ne - 2, pb = ne - 1;
        mv(49, 127), mv(50, 127), step(30), mv(50, 0), step(30), mv(49, 0), step(320);     /* Shift + Note: the returns */
        const int other = C.sxsel[0] == pb + 1 ? pa : pb;
        ev(FM1_EV_KEY, BLACK[other], 1, 100), step(20), ev(FM1_EV_KEY, BLACK[other], 0, 0), step(40);
        ok("F4: a return's effect key, the effect not chosen: inside its pages (C.sxin 2)", C.sxsel[0] == other + 1 && C.sxin[0] == 2);
        int bad = 0;
        for (int v = 0; v < 2; v++) {
            if (v)
                turn(FM1_E_ALGO, C.sxsel[0] == pb + 1 ? -1 : 1), step(20);                  /* the Move's wheel at the chain: the other marked */
            else {                                                                          /* its key + SELECT: moved along the chain, marked */
                const int kk = C.sxsel[0] - 1;
                ev(FM1_EV_KEY, BLACK[kk], 1, 100), step(20), turn(FM1_E_SELECT, kk == pb ? -1 : 1), step(20), ev(FM1_EV_KEY, BLACK[kk], 0, 0), step(40);
            }
            const int box = C.sxsel[0], marked = box >= pa + 1 && box <= pb + 1 && C.sxin[0] == 1, pg0 = marked ? C.sxpg[0][box - 1] : -1;
            said("");
            if (marked)
                ev(FM1_EV_KEY, BLACK[box - 1], 1, 100), step(20), ev(FM1_EV_KEY, BLACK[box - 1], 0, 0), step(40);
            if (!marked || C.sxsel[0] != box || C.sxin[0] != 2 || C.sxpg[0][box - 1] != pg0 || !said(m_sx_dev(&P, 0, box - 1)->say))
                bad++, printf("     F4: %s: box %d marked %d; after its key box %d in %d, page %d (had %d)\n", v ? "marked by ALGORITHM" : "moved by its key + SELECT", box, marked, C.sxsel[0], C.sxin[0], marked ? C.sxpg[0][box - 1] : -1, pg0);
        }
        ok("F4: the effect marked by its key + SELECT, and by ALGORITHM: its key goes inside at the page it had, said by its name", !bad);
        mv(49, 127), mv(50, 127), step(30), mv(50, 0), step(30), mv(49, 0), step(320);     /* the tracks */
        while (m_sx_n(&P, 0) > ne0)
            c_fm1_cmd(FC_STRIP_FX, -1, -1, 0, 1, m_sx_n(&P, 0) - 1, 0), step(10);
        said("");
    }

    /* F5 (the fifth read, docs/M0-AUDIT.md 374): among the returns ENV shows the return's own macros and LFO its own modulators (the first, or
     * their +), as a track's; the hidden track's chosen device is never touched. Ordinary first: a track shown: ENV its macros, LFO its first
     * modulator or the + */
    {
        const int t = C.trk;
        while (fm1_view() != FM1_V_TRACK)
            button(FM1_B_HOME);
        button(FM1_B_ENV);
        const int macs = C.dev[t] == DV_MACS;
        button(FM1_B_LFO);
        ok("F5: a track shown: ENV its macros, LFO its first modulator or their +", macs && (DV_MOD_SLOT(C.dev[t]) >= 0 || C.dev[t] == DV_MODADD));
        ev(FM1_EV_KEY, BLACK[0], 1, 100), step(20), ev(FM1_EV_KEY, BLACK[0], 0, 0), step(40);     /* (the track's first device chosen again) */
        const int d0 = C.dev[t];
        mv(49, 127), mv(50, 127), step(30), mv(50, 0), step(30), mv(49, 0), step(320);     /* Shift + Note: the returns */
        said("");
        button(FM1_B_ENV);
        const int envok = c_lo() == FD_NT && C.sxsel[0] == SXB_MACS && C.sxin[0] == 2 && C.dev[t] == d0;
        button(FM1_B_LFO);
        const int nm = mm_mod_n(&P.sxm[0]);
        const int lfook = c_lo() == FD_NT && C.sxsel[0] == (nm ? SXB_MOD0 : SXB_MODADD) && C.dev[t] == d0;
        ok("F5: among the returns ENV shows return A's macros (inside their page), the hidden track's device untouched", envok);
        ok("F5: .. LFO return A's first modulator or their +, the hidden track's device untouched", lfook);
        mv(49, 127), mv(50, 127), step(30), mv(50, 0), step(30), mv(49, 0), step(320);     /* the tracks */
        said("");
    }

    /* F6 (the fifth read, docs/M0-AUDIT.md 375): leaving FX puts the Move back as it was when FX was entered (mode, page, mixer, the returns'
     * view), and a press after that keeps whose view it was. Ordinary first: Note Mode, a track shown: FX, then HOME: Note Mode, no mixer, the
     * page as it was. Then Session Mode among the returns on CLIP: FX, then HOME: still among the returns */
    {
        int i;
        while (fm1_view() != FM1_V_TRACK)
            button(FM1_B_HOME);
        if (C.sview)
            mv(49, 127), mv(50, 127), step(30), mv(50, 0), step(30), mv(49, 0), step(320);
        if (C.mode != MODE_NOTE)
            mv(50, 127), step(30), mv(50, 0), step(30);
        const int spg0 = C.spg;
        button(FM1_B_FX);
        const int infx = fm1_view() == FM1_V_FX && C.mixer;
        button(FM1_B_HOME);
        ok("F6: Note Mode, a track shown: FX, then HOME: Note Mode, no mixer, the page as it was", infx && fm1_view() == FM1_V_TRACK && C.mode == MODE_NOTE && !C.mixer && C.spg == spg0 && c_lo() == C.trk);
        mv(50, 127), step(30), mv(50, 0), step(30);                                         /* Session Mode .. */
        for (i = 0; i < 12 && C.spg != SP_CLIP; i++)
            mv(14, C.spg < SP_CLIP ? 1 : 127), step(30);                                    /* .. on CLIP .. */
        mv(49, 127), mv(50, 127), step(30), mv(50, 0), step(30), mv(49, 0), step(320);     /* .. among the returns */
        const int setup = C.mode == MODE_SESSION && C.sview && C.spg == SP_CLIP && c_lo() >= FD_NT, lo0 = c_lo();
        button(FM1_B_FX);
        button(FM1_B_HOME);
        ok("F6: set-up: Session Mode among the returns, on CLIP", setup);
        ok("F6: .. FX, then HOME: still among the returns, the same one shown", C.sview && c_lo() == lo0 && fm1_view() == FM1_V_TRACK);
        /* (the sixth review: back as it was for the mode and page too. HOME's TRACK puts Note Mode after the Move is put back, as from any view
         * (Y1); left by ARP, whose TRANSPORT puts no Note Mode, the Move is as FX found it) */
        if (C.mode != MODE_SESSION)
            mv(50, 127), step(30), mv(50, 0), step(30);
        for (i = 0; i < 12 && C.spg != SP_CLIP; i++)
            mv(14, C.spg < SP_CLIP ? 1 : 127), step(30);
        const int setup2 = C.mode == MODE_SESSION && C.sview && C.spg == SP_CLIP && !C.mixer, lo1 = c_lo();
        button(FM1_B_FX);
        button(FM1_B_ARP);
        printf("     F6: Session Mode among the returns on CLIP %d; FX, then ARP: mode %d page %d mixer %d returns %d\n", setup2, C.mode, C.spg, C.mixer, C.sview);
        ok("F6: .. FX, then ARP (TRANSPORT): the mode and page as they were, Session Mode on CLIP, no mixer, the same return",
           setup2 && C.mode == MODE_SESSION && C.spg == SP_CLIP && !C.mixer && C.sview && c_lo() == lo1);
        button(FM1_B_HOME);
        mv(49, 127), mv(50, 127), step(30), mv(50, 0), step(30), mv(49, 0), step(320);     /* the tracks */
        if (C.mode != MODE_NOTE)
            mv(50, 127), step(30), mv(50, 0), step(30);
        said("");
    }

    /* F7 (the fifth read, docs/M0-AUDIT.md 376): the FM-1's Note Mode with no click (Y6) forgets that the mixer was opened from Session Mode, as
     * the Move's own closing of it does. Ordinary first: Note Mode, the mixer opened and closed by Shift + step 12: Note Mode. Then the mixer
     * opened from Session Mode, a white key on the FM-1 (Note Mode, the mixer closed); the mixer opened and closed again: Note Mode still */
    {
        const uint8_t step12[4] = {0x09, 0x90, N_STEP0 + 11, 100}, step12u[4] = {0x09, 0x80, N_STEP0 + 11, 0};
        const int t = C.trk;
        while (fm1_view() != FM1_V_STEPS)
            button(FM1_B_SEQ);
        if (C.sview)
            mv(49, 127), mv(50, 127), step(30), mv(50, 0), step(30), mv(49, 0), step(320);
        if (C.mode != MODE_NOTE)
            mv(50, 127), step(30), mv(50, 0), step(30);
        const int ts = C.spage[t] * 16;
#define F7_MIX() (mv(49, 127), step(20), fd_midi_in(step12), step(30), fd_midi_in(step12u), step(30), mv(49, 0), step(30))
        F7_MIX();
        const int up = C.mixer;
        F7_MIX();
        ok("F7: Note Mode, the mixer opened and shut by Shift + step 12: Note Mode", up && !C.mixer && C.mode == MODE_NOTE);
        mv(50, 127), step(30), mv(50, 0), step(30);                                         /* Session Mode */
        F7_MIX();                                                                           /* the mixer, from Session Mode */
        const int from = C.mixer && C.mode == MODE_NOTE;
        key_tap(WHITE[2]);                                                                  /* the FM-1's step: Note Mode, the mixer closed (Y6) */
        const int y6 = !C.mixer && C.mode == MODE_NOTE;
        F7_MIX(), F7_MIX();
        ok("F7: set-up: the mixer opened from Session Mode, then the FM-1's step: Note Mode, the mixer shut", from && y6);
        ok("F7: .. the mixer opened and shut again from Note Mode: Note Mode, not Session Mode", !C.mixer && C.mode == MODE_NOTE);
#undef F7_MIX
        fd_test_cmd(FC_STEP_CLEAR, t, P.t[t].clip_sel, ts + 2, 0), step(20);
        said("");
    }

    /* F8 (the fifth read, docs/M0-AUDIT.md 377): the FM-1 never reaches Note Mode by a simulated click (with Shift held it would be Shift + Note,
     * which flips the returns' view): it sets Note Mode itself, whose view it is kept. Ordinary first: Session Mode on CLIP, a track shown, a
     * white key: Note Mode, the tracks. Then with GLO held; with the Move's Shift latched; and among the returns with GLO held, a black key:
     * Note Mode, still among the returns, return A's effect chosen */
    {
        const int t = C.trk, ne0 = m_sx_n(&P, 0);
        int i;
        while (fm1_view() != FM1_V_STEPS)
            button(FM1_B_SEQ);
        if (C.sview)
            mv(49, 127), mv(50, 127), step(30), mv(50, 0), step(30), mv(49, 0), step(320);
        if (C.mode != MODE_NOTE)
            mv(50, 127), step(30), mv(50, 0), step(30);
        const int ts = C.spage[t] * 16;
#define F8_CLIP() do { mv(50, 127), step(30), mv(50, 0), step(30); for (i = 0; i < 12 && C.spg != SP_CLIP; i++) mv(14, C.spg < SP_CLIP ? 1 : 127), step(30); } while (0)
#define F8_BACK() do { for (i = 0; i < 3 && C.ov; i++) mv(51, 127), step(20), mv(51, 0), step(20); fd_test_cmd(FC_STEP_CLEAR, t, P.t[t].clip_sel, ts + 2, 0), step(20); } while (0)
        F8_CLIP();
        key_tap(WHITE[2]);
        ok("F8: Session Mode on CLIP, a track shown, a white key: Note Mode, the tracks", C.mode == MODE_NOTE && !C.sview && c_lo() == t);
        F8_BACK();
        {                                                                                   /* (377's GLO check, replaced by R6's rule, 405: GLO + a white key
                                                                                             * is the Move's own Shift + that step, the returns' view with it) */
            int same = 1;
            for (int sc = 0; sc < 4; sc++)
                same &= glo_is_shift(2, sc, 0);
            ok("F8: .. GLO held, white key 3: what the Move's own Shift + step 3 gives from the same state, the returns' view too (four states)", same);
            F8_BACK();
        }
        {                                                                                   /* (377's latched check, replaced by 413's rule: with the Move's Shift
                                                                                             * latched a white key is the Move's own Shift + that step) */
            int same = 1;
            for (int sc = 0; sc < 4; sc++)
                same &= glo_is_shift(2, sc, 1) & glo_is_shift(11, sc, 1);
            ok("413: the Move's Shift latched (a double click), white key 3 and 12: what the Move's own latched Shift + step gives, in four states", same);
            ok("413: .. and among the returns (Note Mode, return A shown), latched, white key 3 and 12: the Move's own", glo_is_shift(2, 4, 1) && glo_is_shift(11, 4, 1));
            F8_BACK();
        }
        while (fm1_view() != FM1_V_TRACK)
            button(FM1_B_HOME);
        c_fm1_cmd(FC_STRIP_FX, -1, -1, 0, 0, IN_LOFI, 0), step(20);
        const int pa = m_sx_n(&P, 0) - 1;
        F8_CLIP();
        mv(49, 127), mv(50, 127), step(30), mv(50, 0), step(30), mv(49, 0), step(320);     /* Session Mode among the returns */
        const int sx = C.mode == MODE_SESSION && C.sview;
        ev(FM1_EV_BUTTON, FM1_B_GLO, 1, 0), step(20);
        ev(FM1_EV_KEY, BLACK[pa], 1, 100), step(20), ev(FM1_EV_KEY, BLACK[pa], 0, 0), step(40);
        ev(FM1_EV_BUTTON, FM1_B_GLO, 0, 0), step(20);
        ok("F8: Session Mode among the returns, GLO held, return A's effect key: Note Mode, still among the returns, that effect chosen",
           sx && C.mode == MODE_NOTE && C.sview && c_lo() == FD_NT && C.sxsel[0] == pa + 1);
        F8_BACK();
        mv(49, 127), mv(50, 127), step(30), mv(50, 0), step(30), mv(49, 0), step(320);     /* the tracks */
        while (m_sx_n(&P, 0) > ne0)
            c_fm1_cmd(FC_STRIP_FX, -1, -1, 0, 1, m_sx_n(&P, 0) - 1, 0), step(10);
#undef F8_CLIP
#undef F8_BACK
        said("");
    }

    /* The fifth read's first to prove (docs/M0-AUDIT.md 378): among the returns BROWSE's FX tab acts on the return shown, never on the hidden
     * track. Ordinary first: a track shown: FX's list, OK: one more effect on the track. Then among the returns: FX's list, OK: one more on
     * return A, the hidden track's chain as it was */
    {
        const int t = C.trk, ne0 = m_sx_n(&P, 0);
        int i;
#define NINS(n) do { n = 0; for (i = 0; i < FD_NINS; i++) n += P.t[t].ins[i] != 0; } while (0)
#define FX_OK() do { button(FM1_B_SAVE); said(""); for (i = 0; i < 5 && !said("Effects"); i++) turn(FM1_E_PRESETS, 1); \
                     turn(FM1_E_SELECT, 1), step(20); ev(FM1_EV_BUTTON, FM1_B_OCTUP, 1, 0), step(20), ev(FM1_EV_BUTTON, FM1_B_OCTUP, 0, 0), step(60); \
                     if (C.ov) mv(51, 127), step(20), mv(51, 0), step(20); button(FM1_B_HOME); } while (0)
        while (P.t[t].ins[0])
            fd_test_cmd(FC_INSERT_SET, t, -1, 0, 0), step(10);                             /* (the hidden track's chain with room) */
        while (fm1_view() != FM1_V_TRACK)
            button(FM1_B_HOME);
        int n0, n1, n2;
        NINS(n0);
        FX_OK();
        NINS(n1);
        ok("BROWSE's FX tab, a track shown: OK puts one more effect on the track", n1 == n0 + 1 && m_sx_n(&P, 0) == ne0);
        mv(49, 127), mv(50, 127), step(30), mv(50, 0), step(30), mv(49, 0), step(320);     /* Shift + Note: the returns */
        FX_OK();
        NINS(n2);
        ok("BROWSE's FX tab among the returns: OK puts one more effect on return A, the hidden track's chain as it was",
           c_lo() == FD_NT && m_sx_n(&P, 0) == ne0 + 1 && n2 == n1);
        /* the other tabs among the returns: each refused in words, no list; after OK or a refusal on every tab the hidden track whole as before */
        {
            static const char *const TABN[5] = {"Synths", "Kits", "Effects", "MIDI effects", "Presets"},
                              *const NEITHER[5] = {"A SYNTH IS NEITHER", "A KIT IS NEITHER", "", "A MIDI EFFECT IS NEITHER", "A TRACK'S PRESET IS NEITHER"};
            static fd_track tk0;
            int words = 0, lists = 0;
            tk0 = P.t[t];
            for (int k = 0; k < 5; k++) {
                if (k == 2)
                    continue;
                button(FM1_B_SAVE), said("");
                for (i = 0; i < 6; i++) {
                    turn(FM1_E_PRESETS, 1);
                    char w2[512];
                    int hit = 0, neither = 0;
                    while (fd_say_take(w2, sizeof w2)) {
                        if (!strcmp(w2, TABN[k]) || strstr(w2, TABN[k]) == w2)
                            hit = 1;
                        if (strstr(w2, NEITHER[k]) && strstr(w2, "RETURN A HOLDS EFFECTS AND MODULATORS ONLY"))
                            neither = 1;
                    }
                    if (hit) {
                        words += neither;
                        lists += C.ov != 0;
                        break;
                    }
                }
                ev(FM1_EV_BUTTON, FM1_B_OCTUP, 1, 0), step(20), ev(FM1_EV_BUTTON, FM1_B_OCTUP, 0, 0), step(60);
                if (C.ov)
                    mv(51, 127), step(20), mv(51, 0), step(20);
                button(FM1_B_HOME);
            }
            ok("BROWSE among the returns: SYNTHS, KITS, MIDI FX and PRESETS each refused in words, no list opened", words == 4 && lists == 0);
            ok("BROWSE among the returns: after OK or a refusal on every tab, the hidden track as it was (its instrument, kit, MIDI effects, effects, preset)",
               !memcmp(&tk0, &P.t[t], sizeof tk0));
        }
        mv(49, 127), mv(50, 127), step(30), mv(50, 0), step(30), mv(49, 0), step(320);     /* the tracks */
        while (m_sx_n(&P, 0) > ne0)
            c_fm1_cmd(FC_STRIP_FX, -1, -1, 0, 1, m_sx_n(&P, 0) - 1, 0), step(10);
        while (P.t[t].ins[0])
            fd_test_cmd(FC_INSERT_SET, t, -1, 0, 0), step(10);
#undef NINS
#undef FX_OK
        said("");
    }

    /* The fifth read's second to prove (docs/M0-AUDIT.md 379): PRESETS among the returns changed the hidden track's choice (C.trk) and said
     * "Track 4" with return A shown. Now it walks RETURN A, RETURN B, the MASTER, as the Move's own track buttons choose them there, said by
     * name; at an end nothing, as at the tracks' ends; C.trk never changed. Ordinary first: a track shown: PRESETS the next track */
    {
        while (fm1_view() != FM1_V_TRACK)
            button(FM1_B_HOME);
        const int t0 = C.trk;
        said("");
        turn(FM1_E_PRESETS, t0 < FD_NT - 1 ? 1 : -1), step(20);
        const int t1 = C.trk;
        ok("PRESETS, a track shown: the next track, said", t1 != t0 && said("Track"));
        mv(49, 127), mv(50, 127), step(30), mv(50, 0), step(30), mv(49, 0), step(320);     /* Shift + Note: the returns */
        if (c_lo() != FD_NT)
            mv(43, 127), step(20), mv(43, 0), step(20);                                    /* (return A's button) */
        const int setup = c_lo() == FD_NT;
        said("");
        turn(FM1_E_PRESETS, 1), step(20);
        const int b = c_lo() == FD_NT + 1 && said("Return B") && C.trk == t1;
        turn(FM1_E_PRESETS, 1), step(20);
        const int m = c_lo() == FD_NT + 2 && said("Master") && C.trk == t1;
        turn(FM1_E_PRESETS, 1), step(20);
        const int end = c_lo() == FD_NT + 2 && C.trk == t1;
        turn(FM1_E_PRESETS, -1), step(20), turn(FM1_E_PRESETS, -1), step(20);
        ok("PRESETS among the returns: return B, the master, nothing past it, return A again, each said; the hidden track's choice kept",
           setup && b && m && end && c_lo() == FD_NT && C.trk == t1);
        mv(49, 127), mv(50, 127), step(30), mv(50, 0), step(30), mv(49, 0), step(320);     /* the tracks */
        turn(FM1_E_PRESETS, t0 < t1 ? -1 : 1), step(20);                                    /* (the track as it was) */
        said("");
    }

    /* G (docs/M0-AUDIT.md 381, prove first): the Move's own buttons only. The mixer opened from Session Mode (Shift + step 12) remembers to
     * go back to the clips when it closes (C.mix_from, 226). Left instead by a quick Note/Session click (on a return's mixer page, where the
     * click is the mode's), it was still remembered: the next mixer, opened and closed from Note Mode, dropped the Move into Session Mode's
     * clips. Ordinary first: opened and closed from Note Mode: Note Mode; from Session Mode: back to the clips */
    {
        const uint8_t step12[4] = {0x09, 0x90, N_STEP0 + 11, 100}, step12u[4] = {0x09, 0x80, N_STEP0 + 11, 0};
        int i;
#define G_MIX() (mv(49, 127), step(20), fd_midi_in(step12), step(30), fd_midi_in(step12u), step(30), mv(49, 0), step(30))
#define G_CLICK() (mv(50, 127), step(30), mv(50, 0), step(30))
        if (C.sview)
            mv(49, 127), G_CLICK(), mv(49, 0), step(30);
        if (C.mode != MODE_NOTE)
            G_CLICK();
        G_MIX(), G_MIX();
        const int note_ok = C.mode == MODE_NOTE && !C.mixer;
        G_CLICK();                                                                          /* Session Mode */
        G_MIX();
        const int from = C.mixer && C.mode == MODE_NOTE;
        G_MIX();
        ok("G: the Move's mixer from Note Mode closes to Note Mode; from Session Mode to its clips, as before",
           note_ok && from && C.mode == MODE_SESSION && C.spg == SP_CLIP && !C.mixer);
        G_MIX();                                                                            /* from Session Mode again .. */
        for (i = 0; i < 12 && C.spg != SP_RA; i++)
            mv(14, C.spg < SP_RA ? 1 : 127), step(30);                                      /* .. the wheel to RETURN A's mixer page .. */
        const int onra = C.mixer && C.spg == SP_RA;
        G_CLICK();                                                                          /* .. a quick click there: the mode's */
        const int left = !C.mixer, mode1 = C.mode;
        if (C.mode != MODE_NOTE)
            G_CLICK();                                                                      /* (Note Mode) */
        const int note2 = C.mode == MODE_NOTE && !C.mixer;
        G_MIX(), G_MIX();                                                                   /* the mixer opened and closed from Note Mode */
        printf("     G: on RETURN A's mixer page %d; the click left the mixer %d (mode %d); Note Mode %d; after a mixer opened and closed from Note Mode: mode %d page %d\n",
               onra, left, mode1, note2, C.mode, C.spg);
        ok("G: the mixer left by a quick click; then a mixer opened and closed from Note Mode closes to Note Mode", onra && left && note2 && C.mode == MODE_NOTE && !C.mixer);
        if (C.mode != MODE_NOTE)
            G_CLICK();
        /* the other ways out of a mixer opened from Session Mode, each followed by a mixer opened and closed from Note Mode: HOME (Back held),
         * Sampling Mode on and off, the grab (Shift + Sampling) on and off */
        int bad = 0;
        const int trk0 = C.trk;
        int kt = 0;
        while (kt < FD_NT - 1 && P.t[kt].type != TY_KIT)
            kt++;
        for (int w = 0; w < 3; w++) {
            if (w == 1)
                fd_test_cmd(FC_TRACK_CHOOSE, -1, -1, kt, 0), step(30);                    /* (Sampling Mode and the grab: a kit's) */
            G_CLICK();                                                                      /* Session Mode */
            G_MIX();                                                                        /* the mixer, from Session Mode */
            const int up = C.mixer && C.mode == MODE_NOTE;
            if (w == 0)
                mv(51, 127), step(400), mv(51, 0), step(30);                                /* Back held: HOME */
            else if (w == 1)
                mv(118, 127), step(20), mv(118, 0), step(30), mv(118, 127), step(20), mv(118, 0), step(30);     /* Sampling Mode on, off */
            else
                mv(49, 127), mv(118, 127), step(20), mv(118, 0), mv(49, 0), step(30), mv(118, 127), step(20), mv(118, 0), step(30);     /* the grab on, off */
            const int out = !C.mixer;
            if (C.mode != MODE_NOTE)
                G_CLICK();
            G_MIX(), G_MIX();
            if (!up || !out || C.mode != MODE_NOTE || C.mixer)
                bad++, printf("     G: way out %d (HOME, Sampling, grab): mixer up %d, left %d, then from Note Mode closed to mode %d page %d\n", w, up, out, C.mode, C.spg);
            if (C.mode != MODE_NOTE)
                G_CLICK();
        }
        fd_test_cmd(FC_TRACK_CHOOSE, -1, -1, trk0, 0), step(30);
        ok("G: HOME, Sampling Mode and the grab out of a mixer opened from Session Mode: a later mixer from Note Mode closes to Note Mode", !bad && P.t[kt].type == TY_KIT);
        G_CLICK(), G_MIX(), G_MIX();
        ok("G: .. and a mixer opened from Session Mode still closes back to its clips", C.mode == MODE_SESSION && C.spg == SP_CLIP && !C.mixer);
        if (C.mode != MODE_NOTE)
            G_CLICK();
#undef G_MIX
#undef G_CLICK
        said("");
    }

    /* R1 (the sixth review, docs/M0-AUDIT.md 400): LFO and ENV pressed in the FX view. Inside FX the Move's mixer is on a return's page, so
     * whose view it is must be asked after leaving FX, never before. Ordinary first: a track shown, TRACK: LFO its modulator. Then a track shown,
     * FX, LFO: the track's modulator, the Move still on the tracks, the returns' marks untouched; FX, ENV: the track's macros. Then among the
     * returns: FX, LFO: return A's modulator; FX, ENV: return A's macros; the hidden track's device untouched */
    {
        const int t = C.trk;
        while (fm1_view() != FM1_V_TRACK)
            button(FM1_B_HOME);
        if (C.sview)
            mv(49, 127), mv(50, 127), step(30), mv(50, 0), step(30), mv(49, 0), step(320);
        if (C.mode != MODE_NOTE)
            mv(50, 127), step(30), mv(50, 0), step(30);
        ev(FM1_EV_KEY, BLACK[0], 1, 100), step(20), ev(FM1_EV_KEY, BLACK[0], 0, 0), step(40);
        button(FM1_B_LFO);
        const int ord = DV_MOD_SLOT(C.dev[t]) >= 0 || C.dev[t] == DV_MODADD;
        ok("R1: a track shown, TRACK: LFO its modulator or their +", ord);
        ev(FM1_EV_KEY, BLACK[0], 1, 100), step(20), ev(FM1_EV_KEY, BLACK[0], 0, 0), step(40);
        const uint8_t sx2 = C.sxin[2], sl2 = C.sxsel[2];
        button(FM1_B_FX);
        const int infx = fm1_view() == FM1_V_FX;
        button(FM1_B_LFO);
        ok("R1: a track shown, FX, LFO: TRACK, the track's modulator, the Move still on the tracks, the master's marks untouched",
           infx && fm1_view() == FM1_V_TRACK && !C.sview && c_lo() == t && (DV_MOD_SLOT(C.dev[t]) >= 0 || C.dev[t] == DV_MODADD) &&
           C.sxin[2] == sx2 && C.sxsel[2] == sl2 && !C.mixer && C.mode == MODE_NOTE);
        button(FM1_B_FX);
        button(FM1_B_ENV);
        ok("R1: a track shown, FX, ENV: TRACK, the track's macros, the Move still on the tracks",
           fm1_view() == FM1_V_TRACK && !C.sview && c_lo() == t && C.dev[t] == DV_MACS && !C.mixer);
        ev(FM1_EV_KEY, BLACK[0], 1, 100), step(20), ev(FM1_EV_KEY, BLACK[0], 0, 0), step(40);
        const int d0 = C.dev[t];
        while (fm1_view() != FM1_V_TRACK)
            button(FM1_B_HOME);
        sm_home();                                                                          /* (its own set-up, whatever the cases before left: 414) */
        mv(49, 127), mv(50, 127), step(30), mv(50, 0), step(30), mv(49, 0), step(320);     /* Shift + Note: the returns */
        if (c_lo() != FD_NT)
            mv(43, 127), step(20), mv(43, 0), step(20);                                    /* (return A's button) */
        button(FM1_B_ENV);                                                                  /* (return A's macros chosen: LFO must move it, 414) */
        const int setup = c_lo() == FD_NT && C.sxsel[0] == SXB_MACS;
        button(FM1_B_FX);
        key_tap(BLACK[2]);                                                                  /* FX on the master's bus: inside FX fm1_sx() is the master's */
        button(FM1_B_LFO);
        const int nm = mm_mod_n(&P.sxm[0]);
        const int lfo = c_lo() == FD_NT && C.sxsel[0] == (nm ? SXB_MOD0 : SXB_MODADD) && C.dev[t] == d0 && fm1_view() == FM1_V_TRACK;
        button(FM1_B_FX);
        key_tap(BLACK[2]);
        button(FM1_B_ENV);
        const int env = c_lo() == FD_NT && C.sxsel[0] == SXB_MACS && C.sxin[0] == 2 && C.dev[t] == d0 && fm1_view() == FM1_V_TRACK;
        printf("     R1: among the returns: set up %d, LFO %d, ENV %d\n", setup, lfo, env);
        ok("R1: among the returns (return A's macros chosen), FX on the master's bus, LFO: return A's modulator; FX, ENV: return A's macros; the hidden track's device untouched",
           setup && lfo && env);
        mv(49, 127), mv(50, 127), step(30), mv(50, 0), step(30), mv(49, 0), step(320);     /* the tracks */
        said("");
    }

    /* R2 (the sixth review, docs/M0-AUDIT.md 401): a refusal is always spoken. What the Move's voice keeps of the words (voice_keeps), not
     * the say queue. Ordinary first: a track shown, BROWSE turned to SYNTHS: the voice keeps "Synths". Then among the returns: PRESETS turned
     * onto SYNTHS: the voice keeps the refusal and the tab's name; BROWSE entered on SYNTHS (SAVE): the voice keeps the refusal */
    {
        int i, hit = 0;
        while (fm1_view() != FM1_V_TRACK)
            button(FM1_B_HOME);
        if (C.sview)
            mv(49, 127), mv(50, 127), step(30), mv(50, 0), step(30), mv(49, 0), step(320);
        button(FM1_B_SAVE);
        said("");
        for (i = 0; i < 6 && !hit; i++)
            turn(FM1_E_PRESETS, 1), hit = !!strstr(voice_keeps(), "Synths");
        ok("R2: a track shown, BROWSE turned to SYNTHS: the voice keeps \"Synths\"", hit);
        if (C.ov)
            mv(51, 127), step(20), mv(51, 0), step(20);
        button(FM1_B_HOME);
        mv(49, 127), mv(50, 127), step(30), mv(50, 0), step(30), mv(49, 0), step(320);     /* Shift + Note: the returns */
        if (c_lo() != FD_NT)
            mv(43, 127), step(20), mv(43, 0), step(20);
        button(FM1_B_SAVE);
        said("");
        char kept[904] = "";
        for (i = 0; i < 6; i++) {
            turn(FM1_E_PRESETS, 1);
            snprintf(kept, sizeof kept, "%s", voice_keeps());
            if (strstr(kept, "Synths"))
                break;
        }
        printf("     R2: PRESETS onto SYNTHS among the returns, the voice keeps \"%s\"\n", kept);
        ok("R2: among the returns, PRESETS onto SYNTHS: the voice keeps the refusal and the tab's name",
           strstr(kept, "Synths") && strstr(kept, "RETURN A HOLDS EFFECTS AND MODULATORS ONLY") && strstr(kept, "A SYNTH IS NEITHER"));
        button(FM1_B_HOME);
        said("");
        button(FM1_B_SAVE);
        snprintf(kept, sizeof kept, "%s", voice_keeps());
        printf("     R2: BROWSE entered on SYNTHS among the returns, the voice keeps \"%s\"\n", kept);
        ok("R2: among the returns, BROWSE entered on SYNTHS: the voice keeps the refusal", strstr(kept, "A SYNTH IS NEITHER") != 0);
        button(FM1_B_HOME);
        mv(49, 127), mv(50, 127), step(30), mv(50, 0), step(30), mv(49, 0), step(320);     /* the tracks */
        said("");
    }

    /* R3 and R8's SELECT (the sixth review, docs/M0-AUDIT.md 402): 379's walk of RETURN A, RETURN B and the MASTER is for the views that show
     * a return as a track (TRACK, STEPS, KEYS, TRANSPORT); in FX, MIX and SESSION, PRESETS (and MIX's SELECT) walk the tracks as before 379.
     * Ordinary first: a track shown, FX: PRESETS the next track. Then FX among the returns: PRESETS the next track, the Move still on FX's bus;
     * MIX and SESSION among the returns: PRESETS and MIX's SELECT the next track. Then 379 itself in KEYS, in STEPS and TRANSPORT, on a
     * strip's mixer page and in Session Mode among the returns: the return or the master, the hidden track's choice kept */
    {
        while (fm1_view() != FM1_V_TRACK)
            button(FM1_B_HOME);
        if (C.sview)
            mv(49, 127), mv(50, 127), step(30), mv(50, 0), step(30), mv(49, 0), step(320);
        if (C.mode != MODE_NOTE)
            mv(50, 127), step(30), mv(50, 0), step(30);
        const int t0 = C.trk, dir = t0 < FD_NT - 1 ? 1 : -1;
        button(FM1_B_FX), said("");
        const int spg0 = C.spg;
        turn(FM1_E_PRESETS, dir);
        ok("R3: a track shown, FX: PRESETS the next track, said, FX's bus still shown",
           C.trk == t0 + dir && said("Track") && fm1_view() == FM1_V_FX && spg0 >= SP_RA && C.spg == spg0 && C.mixer);
        turn(FM1_E_PRESETS, -dir);
        button(FM1_B_HOME);
#define R3_RET() do { mv(49, 127), mv(50, 127), step(30), mv(50, 0), step(30), mv(49, 0), step(320); \
                      if (c_lo() != FD_NT) mv(43, 127), step(20), mv(43, 0), step(20); } while (0)
#define R3_TRK() (mv(49, 127), mv(50, 127), step(30), mv(50, 0), step(30), mv(49, 0), step(320))
        R3_RET();
        const int setup = c_lo() == FD_NT && C.trk == t0;
        button(FM1_B_FX), said("");
        const int spg = C.spg;
        turn(FM1_E_PRESETS, dir);
        const int fx = C.trk == t0 + dir && said("Track") && fm1_view() == FM1_V_FX && C.spg == spg && C.mixer;
        turn(FM1_E_PRESETS, -dir);
        button(FM1_B_HOME);
        ok("R3: among the returns, FX: PRESETS the next track, said, FX's bus still shown", setup && fx && C.trk == t0 && c_lo() == FD_NT);
        button(FM1_B_EDIT), said("");                                                      /* MIX */
        turn(FM1_E_PRESETS, dir);
        const int mixp = C.trk == t0 + dir && said("Track");
        turn(FM1_E_SELECT, -dir);
        const int mixs = C.trk == t0 && said("Track");
        ok("R3, R8: among the returns, MIX: PRESETS and SELECT the tracks, said", mixp && mixs);
        button(FM1_B_HOME);
        while (fm1_view() != FM1_V_SESSION)
            button(FM1_B_SEQ);
        said("");
        turn(FM1_E_PRESETS, dir);
        ok("R3: among the returns, SESSION: PRESETS the next track, said", C.trk == t0 + dir && said("Track"));
        turn(FM1_E_PRESETS, -dir);
        /* 379 where it holds: KEYS, STEPS, TRANSPORT among the returns */
        int bad = 0;
        static const int V[3] = {FM1_B_HOME, FM1_B_SEQ, FM1_B_ARP}, VW[3] = {FM1_V_KEYS, FM1_V_STEPS, FM1_V_TRANSPORT};
        for (int v = 0; v < 3; v++) {
            while (fm1_view() != VW[v])
                button(V[v]);
            if (c_lo() != FD_NT)
                mv(43, 127), step(20), mv(43, 0), step(20);
            said("");
            turn(FM1_E_PRESETS, 1);
            const int b = c_lo() == FD_NT + 1 && C.trk == t0 && said("Return B");
            turn(FM1_E_PRESETS, -1);
            if (!b || c_lo() != FD_NT || C.trk != t0)
                bad++, printf("     R3: view %d among the returns: PRESETS shows %d, track %d\n", VW[v], c_lo(), C.trk);
        }
        ok("R3: 379 kept among the returns in KEYS, STEPS and TRANSPORT: PRESETS return B and back, the hidden track's choice kept", !bad);
        /* on a strip's mixer page (Note Mode, the mixer up on RETURN A's page): TRACK's PRESETS the next strip's page */
        R3_TRK();
        while (fm1_view() != FM1_V_TRACK)
            button(FM1_B_HOME);
        {
            const uint8_t s12[4] = {0x09, 0x90, N_STEP0 + 11, 100}, s12u[4] = {0x09, 0x80, N_STEP0 + 11, 0};
            int i;
            mv(49, 127), step(20), fd_midi_in(s12), step(30), fd_midi_in(s12u), step(30), mv(49, 0), step(30);
            for (i = 0; i < 12 && C.spg != SP_RA; i++)
                mv(14, C.spg < SP_RA ? 1 : 127), step(30);
            const int on = C.mixer && C.spg == SP_RA;
            said("");
            turn(FM1_E_PRESETS, 1);
            const int nx = C.spg == SP_RA + 1 && C.mixer && C.trk == t0 && said("Return B");
            turn(FM1_E_PRESETS, -1);
            ok("R3: 379 on a strip's mixer page: PRESETS the next strip's page and back, the hidden track's choice kept", on && nx && C.spg == SP_RA && C.trk == t0);
            mv(49, 127), step(20), fd_midi_in(s12), step(30), fd_midi_in(s12u), step(30), mv(49, 0), step(30);     /* the mixer shut */
            if (C.mode != MODE_NOTE)
                mv(50, 127), step(30), mv(50, 0), step(30);
        }
        /* Session Mode among the returns (their clips' columns), TRACK: PRESETS return B */
        {
            int i;
            mv(50, 127), step(30), mv(50, 0), step(30);
            for (i = 0; i < 12 && C.spg != SP_CLIP; i++)
                mv(14, C.spg < SP_CLIP ? 1 : 127), step(30);
            R3_RET();
            const int on = C.mode == MODE_SESSION && c_lo() == FD_NT;
            said("");
            turn(FM1_E_PRESETS, 1);
            const int nx = c_lo() == FD_NT + 1 && C.trk == t0 && said("Return B") && C.mode == MODE_SESSION;
            turn(FM1_E_PRESETS, -1);
            ok("R3: 379 in Session Mode among the returns: PRESETS return B and back, the hidden track's choice kept", on && nx && c_lo() == FD_NT && C.trk == t0);
            R3_TRK();
            if (C.mode != MODE_NOTE)
                mv(50, 127), step(30), mv(50, 0), step(30);
        }
#undef R3_RET
#undef R3_TRK
        said("");
    }

    /* R4 (the sixth review, docs/M0-AUDIT.md 403): the link dropped while FX is shown leaves FX as its button would (the Move as it was when FX
     * was entered), then forgets that snapshot, so after relinking no button writes it back over the Move. Ordinary first: Note Mode, a track,
     * FX, HOME: as it was. Then Session Mode among the returns on CLIP, FX, the link dropped: Session Mode among the returns on CLIP, no mixer;
     * the Move then put in Note Mode on the tracks, relinked, HOME: the Move stays as it was put */
    {
        int i;
        while (fm1_view() != FM1_V_TRACK)
            button(FM1_B_HOME);
        if (C.sview)
            mv(49, 127), mv(50, 127), step(30), mv(50, 0), step(30), mv(49, 0), step(320);
        if (C.mode != MODE_NOTE)
            mv(50, 127), step(30), mv(50, 0), step(30);
        const int spg0 = C.spg;
        button(FM1_B_FX), button(FM1_B_HOME);
        ok("R4: Note Mode, a track: FX, HOME: as it was", C.mode == MODE_NOTE && !C.mixer && C.spg == spg0 && !C.sview);
        mv(50, 127), step(30), mv(50, 0), step(30);                                         /* Session Mode .. */
        for (i = 0; i < 12 && C.spg != SP_CLIP; i++)
            mv(14, C.spg < SP_CLIP ? 1 : 127), step(30);                                    /* .. on CLIP .. */
        mv(49, 127), mv(50, 127), step(30), mv(50, 0), step(30), mv(49, 0), step(320);     /* .. among the returns */
        const int setup = C.mode == MODE_SESSION && C.sview && C.spg == SP_CLIP, lo0 = c_lo();
        button(FM1_B_FX);
        const int infx = fm1_view() == FM1_V_FX && C.mixer;
        fd_fm1_linked(0), step(40);
        const int back = C.mode == MODE_SESSION && C.sview && C.spg == SP_CLIP && !C.mixer && c_lo() == lo0;
        printf("     R4: after the drop in FX: mode %d, returns' view %d, page %d, mixer %d\n", C.mode, C.sview, C.spg, C.mixer);
        ok("R4: Session Mode among the returns on CLIP, FX, the link dropped: the Move as it was when FX was entered, the FM-1 on TRACK",
           setup && infx && back && fm1_view() == FM1_V_TRACK);
        mv(49, 127), mv(50, 127), step(30), mv(50, 0), step(30), mv(49, 0), step(320);     /* the tracks .. */
        if (C.mode != MODE_NOTE)
            mv(50, 127), step(30), mv(50, 0), step(30);                                     /* .. in Note Mode */
        const int spg1 = C.spg;
        fd_fm1_linked(1), step(40);
        for (i = 0; i < 2; i++)
            button(FM1_B_HOME);
        printf("     R4: relinked, HOME twice: view %d, mode %d, returns' view %d, page %d, mixer %d\n", fm1_view(), C.mode, C.sview, C.spg, C.mixer);
        ok("R4: .. the Move then put in Note Mode on the tracks, relinked, HOME: the Move stays as it was put (no stale snapshot)",
           C.mode == MODE_NOTE && !C.sview && !C.mixer && C.spg == spg1);
        while (fm1_view() != FM1_V_TRACK)
            button(FM1_B_HOME);
        said("");
    }

    /* R9 (the sixth review, docs/M0-AUDIT.md 404): SELECT on a tracks' mixer page stops at the first half of the first tracks' mixer page
     * (TRACK), never on into the clips' page; ALGORITHM there leaves C.indev alone. Ordinary first: a track's device, no mixer: ALGORITHM is at
     * the chain (C.indev 0). Then Note Mode with the mixer up on LEVEL, and Session Mode on LEVEL: SELECT back ten times stops on TRACK, the
     * mixer page kept, and SELECT on walks back to LEVEL; ALGORITHM keeps C.indev */
    {
        const uint8_t s12[4] = {0x09, 0x90, N_STEP0 + 11, 100}, s12u[4] = {0x09, 0x80, N_STEP0 + 11, 0};
        const int t = C.trk;
        int i, bad = 0;
        while (fm1_view() != FM1_V_TRACK)
            button(FM1_B_HOME);
        if (C.sview)
            mv(49, 127), mv(50, 127), step(30), mv(50, 0), step(30), mv(49, 0), step(320);
        if (C.mode != MODE_NOTE)
            mv(50, 127), step(30), mv(50, 0), step(30);
        C.indev[t] = 1;
        turn(FM1_E_ALGO, 1), turn(FM1_E_ALGO, -1);
        ok("R9: a track's device, no mixer: ALGORITHM at the chain (C.indev 0)", C.indev[t] == 0 && !C.mixer);
        for (int m = 0; m < 2; m++) {
            if (m == 0)
                mv(49, 127), step(20), fd_midi_in(s12), step(30), fd_midi_in(s12u), step(30), mv(49, 0), step(30);     /* the mixer up */
            else
                mv(50, 127), step(30), mv(50, 0), step(30);                                 /* Session Mode */
            for (i = 0; i < 12 && C.spg != SP_LEVEL; i++)
                mv(14, C.spg < SP_LEVEL ? 1 : 127), step(30);
            const int mode = C.mode, on = C.spg == SP_LEVEL && (m ? C.mode == MODE_SESSION : C.mixer);
            for (i = 0; i < 10; i++)
                turn(FM1_E_SELECT, -1);
            const int low = C.spg == SP_TRACK && C.mode == mode && (m || C.mixer);
            for (i = 0; i < 6 && C.spg != SP_LEVEL; i++)
                turn(FM1_E_SELECT, 1);
            const int again = C.spg == SP_LEVEL && C.mode == mode;
            C.indev[t] = 1;
            turn(FM1_E_ALGO, 1), turn(FM1_E_ALGO, -1);
            const int keep = C.indev[t] == 1;
            printf("     R9: %s: on LEVEL %d; SELECT back ten: page %d mode %d mixer %d; on again to LEVEL %d; ALGORITHM kept C.indev %d\n",
                   m ? "Session Mode" : "Note Mode, the mixer up", on, C.spg, C.mode, C.mixer, again, keep);
            bad += !(on && low && again && keep);
            if (m == 0)
                mv(49, 127), step(20), fd_midi_in(s12), step(30), fd_midi_in(s12u), step(30), mv(49, 0), step(30);     /* the mixer shut */
            else {                                                                          /* (to CLIP first: on LEVEL a quick click flips the bank) */
                for (i = 0; i < 12 && C.spg != SP_CLIP; i++)
                    mv(14, C.spg < SP_CLIP ? 1 : 127), step(30);
                mv(50, 127), step(30), mv(50, 0), step(30);                                 /* (the quick click puts the tracks' bank: no poke) */
            }
        }
        ok("R9: on a tracks' mixer page (Note Mode with the mixer, Session Mode) SELECT stops on TRACK and walks back; ALGORITHM keeps C.indev", !bad);
        if (C.mode != MODE_NOTE)
            mv(50, 127), step(30), mv(50, 0), step(30);
        said("");
    }

    /* R7 (the sixth review, docs/M0-AUDIT.md 406, prove first): a step a white key holds, then a list opened from the FM-1 other than through
     * BROWSE (a device's key + ALGORITHM, or + PRESETS): the white key let go while the list is open must not leave the Move's step held.
     * Ordinary first: a step held and let go with no list: let go */
    {
        const int t = C.trk;
        while (fm1_view() != FM1_V_TRACK)
            button(FM1_B_HOME);
        if (C.sview)
            mv(49, 127), mv(50, 127), step(30), mv(50, 0), step(30), mv(49, 0), step(320);
        if (C.mode != MODE_NOTE)
            mv(50, 127), step(30), mv(50, 0), step(30);
        const int ts = C.spage[t] * 16;
        ev(FM1_EV_KEY, WHITE[2], 1, 100), step(40);
        const int held = c_held_steps(0) > 0;
        ev(FM1_EV_KEY, WHITE[2], 0, 0), step(40);
        ok("R7: a step held by a white key and let go, no list: let go", held && c_held_steps(0) == 0);
        int bad = 0;
        for (int e = 0; e < 1; e++) {                                                     /* (PRESETS opens its list by the same line: no device of this
                                                                                             * track has presets to open) */
            const int enc = FM1_E_ALGO;
            int b, i;
            for (b = 0; b < 10; b++) {                                                      /* a device with such a list */
                ev(FM1_EV_KEY, WHITE[2], 1, 100), step(40);
                ev(FM1_EV_KEY, BLACK[b], 1, 100), step(20);
                turn(enc, 1), step(20);
                if (C.ov)
                    break;
                ev(FM1_EV_KEY, BLACK[b], 0, 0), step(20), ev(FM1_EV_KEY, WHITE[2], 0, 0), step(40);
            }
            const int open = C.ov != 0;
            ev(FM1_EV_KEY, WHITE[2], 0, 0), step(40);                                       /* the white key let go, the list open */
            for (i = 0; i < 3 && C.ov; i++)
                mv(51, 127), step(20), mv(51, 0), step(20);                                 /* the Move's Back: the list shut */
            ev(FM1_EV_KEY, BLACK[b < 10 ? b : 0], 0, 0), step(40);
            const int nh = c_held_steps(0);
            printf("     R7: ALGORITHM: list open %d (device key %d); after the white key let go and the list shut, steps held %d\n", open, b, nh);
            bad += !open || nh != 0;
            if (nh)
                fd_midi_in((const uint8_t[4]){0x09, 0x80, N_STEP0 + 2, 0}), step(40);     /* (the Move's step let go) */
        }
        ok("R7: a step held, a device's key + ALGORITHM opens its list, the white key let go: the Move holds no step", !bad);
        fd_test_cmd(FC_STEP_CLEAR, t, P.t[t].clip_sel, ts + 2, 0), step(20);
        said("");
    }

    /* R5 (the sixth review, docs/M0-AUDIT.md 407): a device key held across a view change is let go by the change; its later release does
     * nothing. Ordinary first: a device key held and let go in TRACK: K4 then leaves its power. Then held in TRACK, MIX (EDIT), held past a
     * hold, let go in MIX: track 1 neither muted nor chosen; back in TRACK K4 leaves the device's power. And a track key held in SESSION, MIX,
     * let go: nothing chosen, muted or soloed */
    {
        const int t = C.trk;
        while (fm1_view() != FM1_V_TRACK)
            button(FM1_B_HOME);
        if (C.sview)
            mv(49, 127), mv(50, 127), step(30), mv(50, 0), step(30), mv(49, 0), step(320);
        if (C.mode != MODE_NOTE)
            mv(50, 127), step(30), mv(50, 0), step(30);
        int dk = 1;                                                                         /* (an effect's key: it has a power to toggle) */
        ev(FM1_EV_KEY, BLACK[dk], 1, 100), step(40), ev(FM1_EV_KEY, BLACK[dk], 0, 0), step(40);
        const int dv = C.dev[t];
        const int pw0 = c_dev_off(t, dv);
        turn(FM1_E_K4, 1);
        ok("R5: a device key held and let go in TRACK: K4 then leaves its power", c_dev_off(t, dv) == pw0);
        const int m0 = P.t[0].mute, s0 = P.t[0].solo, trk0 = C.trk;
        ev(FM1_EV_KEY, BLACK[0], 1, 100), step(40);
        button(FM1_B_EDIT);                                                                 /* MIX */
        step(FD_HOLD_MS + 100);
        ev(FM1_EV_KEY, BLACK[0], 0, 0), step(40);
        const int mix = P.t[0].mute == m0 && P.t[0].solo == s0 && C.trk == trk0;
        button(FM1_B_HOME);
        ev(FM1_EV_KEY, BLACK[dk], 1, 100), step(40);
        button(FM1_B_EDIT);
        ev(FM1_EV_KEY, BLACK[dk], 0, 0), step(40);                                         /* (let go in MIX: before 407 a tap there chose track 2) */
        const int chosen2 = C.trk;
        button(FM1_B_HOME);
        const int pw1 = c_dev_off(t, dv);
        turn(FM1_E_K4, 1);
        const int k4 = c_dev_off(t, dv) == pw1 && chosen2 == t;
        printf("     R5: let go in MIX: track 1 mute %d->%d solo %d->%d, chosen %d->%d; the second let go: chosen %d; K4 after: power %d->%d\n", m0, P.t[0].mute,
               s0, P.t[0].solo, trk0, C.trk, chosen2 + 1, pw1, c_dev_off(t, dv));
        ok("R5: a device key held in TRACK, MIX, let go: track 1 neither muted, soloed nor chosen", mix);
        ok("R5: a device key held in TRACK, let go in MIX (nothing chosen), back in TRACK: K4 then leaves its power (the key no longer held)", k4);
        if (P.t[0].mute != m0)
            c_fm1_cmd(FC_TRACK_MUTE, 0, -1, m0, 0, 0, 0), step(20);
        if (C.trk != trk0)
            fd_test_cmd(FC_TRACK_CHOOSE, -1, -1, trk0, 0), step(20);
        if (c_dev_off(t, dv) != pw0)
            turn(FM1_E_K4, 1);
        /* a list left open by the device key: held, ALGORITHM opens what can replace it, MIX, let go there: nothing loaded, the list left open */
        {
            static fd_track tk0;
            tk0 = P.t[t];
            ev(FM1_EV_KEY, BLACK[0], 1, 100), step(20);
            turn(FM1_E_ALGO, 1), step(20);
            const int open = C.ov != 0;
            button(FM1_B_EDIT);
            ev(FM1_EV_KEY, BLACK[0], 0, 0), step(60);
            const int still = C.ov != 0, same = tk0.type == P.t[t].type && !memcmp(tk0.ins, P.t[t].ins, sizeof tk0.ins) && !memcmp(tk0.mfx, P.t[t].mfx, sizeof tk0.mfx);
            printf("     R5: the list opened %d, left open %d, the track's type, instruments and MIDI effects as they were %d (its chosen device is the key's)\n",
                   open, still, same);
            ok("R5: a device key held, its list opened by ALGORITHM, MIX, the key let go: nothing loaded, the list left open", open && still && same);
            for (int i = 0; i < 3 && C.ov; i++)
                mv(51, 127), step(20), mv(51, 0), step(20);
            button(FM1_B_HOME);
        }
        /* a track key held in SESSION (it chose the track), MIX, held past a hold, let go: nothing muted or soloed; back in SESSION a white key is
         * a scene (the held track forgotten: F.held_trk) */
        while (fm1_view() != FM1_V_SESSION)
            button(FM1_B_SEQ);
        const int other = trk0 ? 0 : 1, mo = P.t[other].mute, so = P.t[other].solo;
        ev(FM1_EV_KEY, BLACK[other], 1, 100), step(40);
        const int chose = C.trk == other;
        button(FM1_B_EDIT);
        step(FD_HOLD_MS + 100);
        ev(FM1_EV_KEY, BLACK[other], 0, 0), step(40);
        ok("R5: a track key held in SESSION (it chose the track), MIX, held past a hold, let go: nothing chosen, muted or soloed",
           chose && C.trk == other && P.t[other].mute == mo && P.t[other].solo == so);
        ev(FM1_EV_KEY, BLACK[other], 1, 100), step(40);                                    /* held again in SESSION .. */
        button(FM1_B_EDIT);
        while (fm1_view() != FM1_V_SESSION)
            button(FM1_B_SEQ);                                                              /* .. MIX and back, still held */
        said("");
        ev(FM1_EV_KEY, WHITE[15], 1, 100), step(40), ev(FM1_EV_KEY, WHITE[15], 0, 0), step(40);
        const int scene = said("Scene 16");
        ev(FM1_EV_KEY, BLACK[other], 0, 0), step(40);
        ok("R5: a track key held across a view change, then a white key in SESSION: a scene, not that track's clip (the held track forgotten)", scene);
        if (Q.playing)
            mv(85, 127), step(20), mv(85, 0), step(40);                                     /* (the Move's Play: stopped) */
        if (P.t[other].mute != mo)
            c_fm1_cmd(FC_TRACK_MUTE, other, -1, mo, 0, 0, 0), step(20);
        fd_test_cmd(FC_TRACK_CHOOSE, -1, -1, trk0, 0), step(20);
        button(FM1_B_HOME);
        said("");
    }

    /* R10 (the sixth review, docs/M0-AUDIT.md 408): a white key's release never calls note_mode(). A kit's track in Session Mode on CLIP, TRACK:
     * B11 held, a white key picks a pad (no step, no mode change), B11 let go first, then the white key: Session Mode still. Ordinary first: the
     * same press with B11 held at both ends: Session Mode, the pad picked */
    {
        int kt = 0, i;
        const int trk0 = C.trk;
        while (kt < FD_NT - 1 && P.t[kt].type != TY_KIT)
            kt++;
        fd_test_cmd(FC_TRACK_CHOOSE, -1, -1, kt, 0), step(30);
        while (fm1_view() != FM1_V_TRACK)
            button(FM1_B_HOME);
        if (C.sview)
            mv(49, 127), mv(50, 127), step(30), mv(50, 0), step(30), mv(49, 0), step(320);
        if (C.mode != MODE_SESSION)
            mv(50, 127), step(30), mv(50, 0), step(30);
        for (i = 0; i < 12 && C.spg != SP_CLIP; i++)
            mv(14, C.spg < SP_CLIP ? 1 : 127), step(30);
        const int setup = P.t[kt].type == TY_KIT && C.mode == MODE_SESSION && C.spg == SP_CLIP;
        ev(FM1_EV_KEY, 25, 1, 100), step(40);
        ev(FM1_EV_KEY, WHITE[2], 1, 100), step(40), ev(FM1_EV_KEY, WHITE[2], 0, 0), step(40);
        ev(FM1_EV_KEY, 25, 0, 0), step(40);
        ok("R10: a kit in Session Mode, B11 held, a white key: the pad picked, Session Mode", setup && C.mode == MODE_SESSION && (P.t[kt].pad_sel & 15) == 2);
        ev(FM1_EV_KEY, 25, 1, 100), step(40);
        ev(FM1_EV_KEY, WHITE[3], 1, 100), step(40);
        ev(FM1_EV_KEY, 25, 0, 0), step(40);                                                 /* B11 let go first */
        ev(FM1_EV_KEY, WHITE[3], 0, 0), step(40);
        printf("     R10: B11 let go before the white key: mode %d, steps held %d\n", C.mode, c_held_steps(0));
        ok("R10: .. B11 let go before the white key: Session Mode still, no step held", C.mode == MODE_SESSION && c_held_steps(0) == 0);
        if (C.mode != MODE_NOTE)
            mv(50, 127), step(30), mv(50, 0), step(30);
        fd_test_cmd(FC_TRACK_CHOOSE, -1, -1, trk0, 0), step(30);
        said("");
    }

    /* R6 (the sixth review, docs/M0-AUDIT.md 405): GLO + a white key is the Move's Shift + that step in the Move's present state, with no Note
     * Mode put before it. The Move's own Shift + step 12 is the measure (glo_is_shift). Ordinary first: Note Mode, no mixer. Then Note Mode with
     * the mixer up on LEVEL; Session Mode on CLIP; Session Mode on LEVEL */
    {
        while (fm1_view() != FM1_V_STEPS)
            button(FM1_B_SEQ);
        ok("R6: Note Mode, no mixer: GLO + white key 12 is the Move's Shift + step 12", glo_is_shift(11, 0, 0));
        const int a = glo_is_shift(11, 1, 0), b = glo_is_shift(11, 2, 0), c = glo_is_shift(11, 3, 0);
        ok("R6: Note Mode with the mixer up, Session Mode on CLIP and on LEVEL: GLO + white key 12 is the Move's Shift + step 12", a && b && c);
        said("");
    }

    /* The FX guard (the sixth review, the design session's answer to R1's list, docs/M0-AUDIT.md 410): in FX the Move is on the shown bus's
     * mixer page, where its steps are that bus's clip's (236), so the white keys, B11's pages and B11 with a step held act on the bus's clip;
     * the chosen track's own clip, its step page and its locks are never touched; the white key's press (steps_key's note_mode()) changes
     * nothing of the Move's mode, mixer, page or bank; leaving FX puts the Move back as it was */
    {
        static fd_clip tc0, bc0;
        while (fm1_view() != FM1_V_TRACK)
            button(FM1_B_HOME);
        sm_home();
        const int t = C.trk, tpg = C.spage[t], at0[6] = {C.mode, C.mixer, C.spg, C.mixbank, C.sview, C.tset};
        tc0 = P.t[t].clip[P.t[t].clip_sel];
        button(FM1_B_FX);
        const int bus = C.spg - SP_RA, lo = FD_NT + bus, fx0[4] = {C.mode, C.mixer, C.spg, C.mixbank};
        fd_clip *bc = &P.sclip[bus][P.ssel[bus] & (FD_NC - 1)];
        bc0 = *bc;
        const int bpg = C.spage[lo], s = bpg * 16 + 4;
        const int on0 = c_step_on(lo, bc, s);
        key_tap(WHITE[4]);
#define FXG_SAME() (!memcmp(&tc0, &P.t[t].clip[P.t[t].clip_sel], sizeof tc0) && C.spage[t] == tpg)
#define FXG_FX() (C.mode == fx0[0] && C.mixer == fx0[1] && C.spg == fx0[2] && C.mixbank == fx0[3] && fm1_view() == FM1_V_FX)
        const int put = c_step_on(lo, bc, s) != on0, same1 = FXG_SAME(), fx1 = FXG_FX();
        printf("     FX guard: bus %d; white key 5: the bus's step %d %d -> %d; the track untouched %d; the Move kept in FX %d (mode %d mixer %d page %d bank %d)\n",
               bus, s + 1, on0, c_step_on(lo, bc, s), same1, fx1, C.mode, C.mixer, C.spg, C.mixbank);
        ok("FX guard: a white key puts a step on the bus's clip; the chosen track's clip and step page untouched", fx0[0] == at0[0] && put && same1);
        ok("FX guard: .. its press (steps_key's note_mode) changes nothing: the mixer up on the bus's page, the mode and bank kept", fx1);
        ev(FM1_EV_KEY, 25, 1, 100), step(20);
        key_tap(BLACK[1]);
        const int pg2 = C.spage[lo] == 1, same2 = FXG_SAME(), fx2 = FXG_FX();
        key_tap(BLACK[bpg < 8 ? bpg : 0]);
        ev(FM1_EV_KEY, 25, 0, 0), step(40);
        ok("FX guard: B11 held + B2: the bus's step page 2; the chosen track's clip and step page untouched; the Move kept in FX", pg2 && same2 && fx2 && C.spage[lo] == bpg);
        const int nl0 = bc->nl;
        ev(FM1_EV_KEY, WHITE[4], 1, 100), step(40);
        turn(FM1_E_K1, 3), step(20);
        ev(FM1_EV_KEY, WHITE[4], 0, 0), step(40);
        const int nl1 = bc->nl;
        said("");
        ev(FM1_EV_KEY, WHITE[4], 1, 100), step(40);
        ev(FM1_EV_KEY, 25, 1, 100), step(40);
        const int reset = said("reset");
        ev(FM1_EV_KEY, 25, 0, 0), step(20);
        ev(FM1_EV_KEY, WHITE[4], 0, 0), step(40);
        printf("     FX guard: locks on the bus's clip %d, after a step held and K1 turned %d, after B11 with it held %d; said reset %d\n", nl0, nl1, bc->nl, reset);
        ok("FX guard: B11 with a step held: the bus's clip's locks 0, 1 (a step held, K1), 0 (B11), said; the chosen track's clip, its step page and its locks untouched",
           reset && nl0 == 0 && nl1 == 1 && bc->nl == 0 && FXG_SAME() && FXG_FX());
        if (c_step_on(lo, bc, s) != on0)
            key_tap(WHITE[4]);                                                              /* (the bus's step as it was) */
        button(FM1_B_HOME);
        const int at1[6] = {C.mode, C.mixer, C.spg, C.mixbank, C.sview, C.tset};
        ok("FX guard: leaving FX puts the Move back as it was (mode, page, mixer, bank, the returns' view)", !memcmp(at0, at1, sizeof at0) && FXG_SAME());
#undef FXG_SAME
#undef FXG_FX
        said("");
    }

    /* 411 (the reader of 407): a CHORALROOT type key held across a view change. What a key pressed, its own release ends, whatever is shown: the
     * type key's bit in the device and the Move's chord key held (C.cr_down) are let go at its release in every view. Ordinary first: pressed
     * and let go in TRACK. Then pressed in TRACK, let go in MIX (EDIT), and in KEYS (HOME) */
    {
        const int t = C.trk;
        while (fm1_view() != FM1_V_TRACK)
            button(FM1_B_HOME);
        sm_home();
        const int pl = c_fm1_cmd(FC_MIDI_FX, t, -1, 1, -1, MZ_CROOT, 0);
        step(20);
        int sl = -1;
        for (int i = 0; i < FD_NMFX; i++)
            if (P.t[t].mfx[i] == MZ_CROOT)
                sl = i;
        ev(FM1_EV_BUTTON, FM1_B_SEL, 1, 0), step(400);
        said("");
        for (int i = 0; i < 4 && !said("Choral Root"); i++)
            turn(FM1_E_SELECT, 1);
        ev(FM1_EV_BUTTON, FM1_B_SEL, 0, 0), step(20);
        const int on = sl >= 0 && said("Choral Root");
#define CR_BIT() (sl >= 0 ? (P.t[t].mblob[sl][0] & 255) & 1 : -1)
#define CR_TAP() (ev(FM1_EV_KEY, 1, 1, 100), step(40), ev(FM1_EV_KEY, 1, 0, 0), step(40))
        /* LOCK on (its first): a press puts the type down or up, its release lets the Move's chord key go */
        const int lk = sl >= 0 && P.t[t].mfxp[sl][0] >= 0.5f, b0 = CR_BIT();
        CR_TAP();
        const int b1 = CR_BIT(), cd1 = C.cr_down & 1;
        CR_TAP();
        ok("411: CHORALROOT's layout, LOCK on, DIM tapped twice in TRACK: down, then up; the Move's chord key let go each time",
           on && lk && b1 == !b0 && !cd1 && CR_BIT() == b0 && !(C.cr_down & 1));
        int bad = 0;
        for (int v = 0; v < 2; v++) {
            const int c0 = CR_BIT();
            ev(FM1_EV_KEY, 1, 1, 100), step(40);
            button(v ? FM1_B_HOME : FM1_B_EDIT);                                            /* MIX, or KEYS */
            ev(FM1_EV_KEY, 1, 0, 0), step(40);
            const int held = C.cr_down & 1, c1 = CR_BIT();
            while (fm1_view() != FM1_V_TRACK)
                button(FM1_B_HOME);
            CR_TAP();                                                                       /* the next press: not swallowed */
            printf("     411: LOCK on, DIM held in TRACK, let go in %s: the Move's chord key held %d; in the device %d, %d, then a tap in TRACK %d\n",
                   v ? "KEYS" : "MIX", held, c0, c1, CR_BIT());
            bad += held || c1 != !c0 || CR_BIT() != c0;
            C.cr_down = 0;
        }
        ok("411: LOCK on, DIM held in TRACK, let go in MIX and in KEYS: the Move's chord key let go, the next press in TRACK not swallowed", !bad);
        /* LOCK off: down while held */
        c_fm1_cmd(FC_PARAM_SET, t, -1, 0, -1, (int)P.t[t].id_mfx[sl], 0), step(20);
        const int unl = P.t[t].mfxp[sl][0] < 0.5f;
        ev(FM1_EV_KEY, 1, 1, 100), step(40);
        const int dn = CR_BIT() == 1;
        ev(FM1_EV_KEY, 1, 0, 0), step(40);
        ok("411: LOCK off, DIM held and let go in TRACK: down while held, then up", unl && dn && CR_BIT() == 0 && !(C.cr_down & 1));
        bad = 0;
        for (int v = 0; v < 2; v++) {
            ev(FM1_EV_KEY, 1, 1, 100), step(40);
            const int d1 = CR_BIT() == 1;
            button(v ? FM1_B_HOME : FM1_B_EDIT);
            ev(FM1_EV_KEY, 1, 0, 0), step(40);
            printf("     411: LOCK off, DIM held in TRACK, let go in %s: in the device %d -> %d, the Move's chord key held %d\n", v ? "KEYS" : "MIX", d1, CR_BIT(), C.cr_down & 1);
            bad += !d1 || CR_BIT() != 0 || (C.cr_down & 1);
            C.cr_down = 0;
            while (fm1_view() != FM1_V_TRACK)
                button(FM1_B_HOME);
        }
        ok("411: LOCK off, DIM held in TRACK, let go in MIX and in KEYS: up in the device, the Move's chord key let go", !bad);
        {                                                                                   /* .. and with another track chosen in MIX meanwhile */
            const int o = t == 4 ? 5 : 4;                                                  /* (B5 or B6: B1-B3 are DIM's own keys' neighbours, B1 DIM itself) */
            ev(FM1_EV_KEY, 1, 1, 100), step(40);
            const int d1 = CR_BIT() == 1;
            button(FM1_B_EDIT);
            ev(FM1_EV_KEY, BLACK[o], 1, 100), step(40), ev(FM1_EV_KEY, BLACK[o], 0, 0), step(400);     /* a tap: track o chosen */
            const int chose = C.trk == o;
            ev(FM1_EV_KEY, 1, 0, 0), step(40);
            printf("     411: LOCK off, DIM held, MIX, track %d chosen %d, let go: in the device %d -> %d, the Move's chord key held %d\n", o + 1, chose, d1, CR_BIT(), C.cr_down & 1);
            ok("411: .. held in TRACK, another track chosen in MIX, let go: up on the track it went down on", d1 && chose && CR_BIT() == 0 && !(C.cr_down & 1));
            fd_test_cmd(FC_TRACK_CHOOSE, -1, -1, t, 0), step(20);
            C.cr_down = 0;
            while (fm1_view() != FM1_V_TRACK)
                button(FM1_B_HOME);
        }
#undef CR_TAP
#undef CR_BIT
        button(FM1_B_SEL);                                                                  /* (the layout off) */
        if (pl >= 0 && sl >= 0)
            c_fm1_cmd(FC_MIDI_FX, t, -1, 0, sl, 0, 0), step(20);
        C.cr_down = 0;                                                                      /* (the test's own: nothing left held for the blocks after a FAIL) */
        said("");
    }

    /* 412 (the reader of 406): lists and held steps. (b) A step's release that arrives while a list is open marks it not held, with no click, no
     * toggle and no lock: the Move's own buttons (step 3 held, Shift + step 2 opens Setup's list, step 3 let go, the list shut) and the FM-1
     * (white key 3 held, GLO + white key 2, white key 3 let go, the list shut). (a) A device key's ALGORITHM or PRESETS lets the held steps go
     * only when a list really opens: on a device with no presets the Move still holds the step while the white key is down; when a list opens
     * the step is let go with no toggle */
    {
        const uint8_t s3[4] = {0x09, 0x90, N_STEP0 + 2, 100}, s3u[4] = {0x09, 0x80, N_STEP0 + 2, 0}, s2[4] = {0x09, 0x90, N_STEP0 + 1, 100},
                      s2u[4] = {0x09, 0x80, N_STEP0 + 1, 0};
        int i;
        while (fm1_view() != FM1_V_TRACK)
            button(FM1_B_HOME);
        sm_home();
        const int t = C.trk, s = C.spage[t] * 16 + 2;
#define ON3() c_step_on(t, &P.t[t].clip[P.t[t].clip_sel], s)
#define SHUT() do { for (i = 0; i < 3 && C.ov; i++) mv(51, 127), step(20), mv(51, 0), step(20); } while (0)
        const int on0 = ON3();
        fd_midi_in(s3), step(40);
        mv(49, 127), step(20), fd_midi_in(s2), step(30), fd_midi_in(s2u), step(30), mv(49, 0), step(30);
        const int open1 = C.ov != 0;
        fd_midi_in(s3u), step(40);
        SHUT();
        const int h1 = c_held_steps(0), o1 = ON3();
        printf("     412: the Move's own: list open %d; after step 3 let go and the list shut, steps held %d, step 3 %d (was %d)\n", open1, h1, o1, on0);
        ok("412: the Move's own: step 3 held, Shift + step 2's list, step 3 let go while it is open, the list shut: no step held, step 3 as it was", open1 && !h1 && o1 == on0);
        if (h1)
            fd_midi_in(s3u), step(40);
        ev(FM1_EV_KEY, WHITE[2], 1, 100), step(40);
        ev(FM1_EV_BUTTON, FM1_B_GLO, 1, 0), step(20), key_tap(WHITE[1]), ev(FM1_EV_BUTTON, FM1_B_GLO, 0, 0), step(30);
        const int open2 = C.ov != 0;
        ev(FM1_EV_KEY, WHITE[2], 0, 0), step(40);
        SHUT();
        const int h2 = c_held_steps(0), o2 = ON3();
        printf("     412: the FM-1: list open %d; after white key 3 let go and the list shut, steps held %d, step 3 %d (was %d)\n", open2, h2, o2, on0);
        ok("412: the FM-1: white key 3 held, GLO + white key 2's list, white key 3 let go while it is open, the list shut: no step held, step 3 as it was",
           open2 && !h2 && o2 == on0);
        if (h2)
            fd_midi_in(s3u), step(40);
        /* (a) */
        ev(FM1_EV_KEY, WHITE[2], 1, 100), step(40);
        ev(FM1_EV_KEY, BLACK[0], 1, 100), step(20);
        turn(FM1_E_PRESETS, 1), step(20);
        const int nolist = !C.ov, still = c_held_steps(0) == 1;
        ev(FM1_EV_KEY, BLACK[0], 0, 0), step(20);
        ev(FM1_EV_KEY, WHITE[2], 0, 0), step(40);
        printf("     412: (a) PRESETS on a device with none: list %d; the Move's step held while the white key is down %d\n", !nolist, still);
        ok("412: (a) a step held, a device key + PRESETS where there are none: no list, and the Move still holds the step while the white key is down", nolist && still);
        SHUT();
        if (ON3() != on0)
            fd_test_cmd(FC_STEP_CLEAR, t, P.t[t].clip_sel, s, 0), step(20);
        const int on1 = ON3();
        ev(FM1_EV_KEY, WHITE[2], 1, 100), step(40);
        ev(FM1_EV_KEY, BLACK[0], 1, 100), step(20);
        turn(FM1_E_ALGO, 1), step(20);
        const int open3 = C.ov != 0, h3 = c_held_steps(0);
        ev(FM1_EV_KEY, WHITE[2], 0, 0), step(40);
        SHUT();
        ev(FM1_EV_KEY, BLACK[0], 0, 0), step(40);
        printf("     412: (a) ALGORITHM's list open %d, steps held then %d; after, steps held %d, step 3 %d (was %d)\n", open3, h3, c_held_steps(0), ON3(), on1);
        ok("412: (a) a step held, a device key + ALGORITHM opens its list: the step let go, not toggled", open3 && !h3 && !c_held_steps(0) && ON3() == on1);
        if (ON3() != on0)
            fd_test_cmd(FC_STEP_CLEAR, t, P.t[t].clip_sel, s, 0), step(20);
#undef ON3
#undef SHUT
        said("");
    }

    /* 414 (c), prove first: FX entered with the Move's mixer opened from Session Mode; in FX GLO + white key 12 (the Move's Shift + step 12) shuts
     * it, which forgets where it was opened from; leaving FX puts the mixer back up. Does the mixer then still close back to the clips?
     * Ordinary first: the same with no FX: the mixer opened from Session Mode closes back to its clips */
    {
        while (fm1_view() != FM1_V_TRACK)
            button(FM1_B_HOME);
        sm_home();
        mv(50, 127), step(30), mv(50, 0), step(30);                                         /* Session Mode */
        sm_mix();                                                                           /* the mixer, from Session Mode */
        const int up = C.mixer && C.mode == MODE_NOTE && C.mix_from;
        sm_mix();
        ok("414 (c): the mixer opened from Session Mode closes back to its clips", up && !C.mixer && C.mode == MODE_SESSION && C.spg == SP_CLIP);
        sm_mix();
        const int up2 = C.mixer && C.mix_from;
        button(FM1_B_FX);
        ev(FM1_EV_BUTTON, FM1_B_GLO, 1, 0), step(20), key_tap(WHITE[11]), ev(FM1_EV_BUTTON, FM1_B_GLO, 0, 0), step(30);
        button(FM1_B_HOME);
        const int back = C.mixer && C.mode == MODE_NOTE, from = C.mix_from;
        sm_mix();
        printf("     414 (c): FX entered with the mixer from Session Mode %d; GLO + white key 12 in FX, HOME: mixer %d mode %d from %d; the mixer shut: mode %d page %d\n",
               up2, back, C.mode, from, C.mode, C.spg);
        ok("414 (c): .. FX, GLO + white key 12 there, FX left: the mixer as it was, and it still closes back to the clips",
           up2 && back && C.mode == MODE_SESSION && C.spg == SP_CLIP && !C.mixer);
        sm_home();
        said("");
    }

    /* 414 (a), R9's other end: SELECT forward stops at the last tracks' mixer page (SEND B), never onto RETURN A's, and walks back from there;
     * ALGORITHM walks as the Move's wheel does (onto the clips' page too) and, while the mixer is up on any page, leaves C.indev alone. Note
     * Mode with the mixer up, and Session Mode, each from LEVEL */
    {
        const int t = C.trk;
        int i, bad = 0;
        while (fm1_view() != FM1_V_TRACK)
            button(FM1_B_HOME);
        sm_home();
        int bad441 = 0;
        for (int m = 0; m < 2; m++) {
            turn(FM1_E_SELECT, 1);                                                          /* (into the device's pages by a press: C.indev 1, 441) */
            const int in0 = C.indev[t];
            if (m == 0)
                sm_mix();
            else
                mv(50, 127), step(30), mv(50, 0), step(30);
            sm_page(SP_LEVEL);
            const int mode = C.mode;
            for (i = 0; i < 16; i++)
                turn(FM1_E_SELECT, 1);
            const int hi = C.spg;
            for (i = 0; i < 12 && C.spg != SP_LEVEL; i++)
                turn(FM1_E_SELECT, -1);
            const int back = C.spg == SP_LEVEL && C.mode == mode;
            printf("     414 (a): %s: SELECT on sixteen: page %d; back to LEVEL %d\n", m ? "Session Mode" : "Note Mode, the mixer up", hi, back);
            bad += hi != SP_SB || !back;
            /* ALGORITHM back onto the clips' page, then one more each way there: C.indev left alone in either mode (441) */
            const int in1 = C.indev[t];
            for (i = 0; i < 4 && C.spg != SP_CLIP; i++)
                turn(FM1_E_ALGO, -1);
            const int onclip = C.spg == SP_CLIP && C.mode == mode, keep = C.indev[t] == 1;
            turn(FM1_E_ALGO, -1), turn(FM1_E_ALGO, 1);
            printf("     441: %s: into the device's pages %d (still %d on LEVEL); ALGORITHM onto the clips' page %d, C.indev kept %d, after two more turns there %d\n",
                   m ? "Session Mode" : "Note Mode, the mixer up", in0, in1, onclip, keep, C.indev[t]);
            bad441 += !in0 || !in1 || !onclip || !keep || C.indev[t] != 1;
            sm_page(SP_LEVEL);
            sm_home();
        }
        ok("441: ALGORITHM onto the clips' page and on there, in Note Mode with the mixer up and in Session Mode: C.indev left alone", !bad441);
        ok("414 (a): SELECT stops at SEND B and walks back", !bad);
        said("");
    }

    /* 414 (b): LFO from FX on a track says the view once, with the modulator. Ordinary first: LFO from TRACK: once */
    {
        const int t = C.trk;
        int bad = 0;
        while (fm1_view() != FM1_V_TRACK)
            button(FM1_B_HOME);
        sm_home();
        for (int fx = 0; fx < 2; fx++) {
            ev(FM1_EV_KEY, BLACK[0], 1, 100), step(20), ev(FM1_EV_KEY, BLACK[0], 0, 0), step(40);     /* (the track's first device chosen) */
            if (fx)
                button(FM1_B_FX);
            said("");
            button(FM1_B_LFO);
            const fd_dev *d = c_dev(t);
            char w[512];
            int n = 0, with = 0;
            while (fd_say_take(w, sizeof w))
                if (strstr(w, "FM-1, track"))
                    n++, with |= d && strstr(w, d->say) != 0;
            printf("     414 (b): LFO from %s: the view said %d times, with the modulator %d\n", fx ? "FX" : "TRACK", n, with);
            bad += n != 1 || !with;
        }
        ok("414 (b): LFO from TRACK and from FX on a track: the view said once, with the modulator", !bad);
        said("");
    }

    /* 414, the design session's addendum to 412: the other step states with a list open, by the Move's own buttons. A page held in loop mode
     * (Loop held), and a strip's step (among the returns), each held, Shift + step 2 opens Setup's list, the step let go while it is open, the list
     * shut: no step held, the page shown and the strip's step as they were (no tap, no toggle) */
    {
        const uint8_t s3[4] = {0x09, 0x90, N_STEP0 + 2, 100}, s3u[4] = {0x09, 0x80, N_STEP0 + 2, 0}, s2[4] = {0x09, 0x90, N_STEP0 + 1, 100},
                      s2u[4] = {0x09, 0x80, N_STEP0 + 1, 0};
        int i;
        while (fm1_view() != FM1_V_TRACK)
            button(FM1_B_HOME);
        sm_home();
        const int t = C.trk, pg0 = C.spage[t];
        mv(58, 127), step(30);                                                              /* Loop held: the steps are pages */
        const int loop = c_loop_mode();
        fd_midi_in(s3), step(40);
        const int dn = C.step[2].down;
        mv(49, 127), step(20), fd_midi_in(s2), step(30), fd_midi_in(s2u), step(30), mv(49, 0), step(30);
        const int open = C.ov != 0;
        fd_midi_in(s3u), step(40);
        for (i = 0; i < 3 && C.ov; i++)
            mv(51, 127), step(20), mv(51, 0), step(20);
        const int held = C.step[2].down, inloop = c_loop_mode();                            /* (Loop still held: letting it go clears the pages' presses) */
        mv(58, 0), step(30);
        printf("     414+: loop mode %d, page 3 held %d, the list %d; after, Loop still held (%d): page 3 held %d, page shown %d (was %d)\n", loop, dn, open, inloop,
               held, C.spage[t], pg0);
        ok("414+: loop mode, a page held, Shift + step 2's list, the page let go while it is open, the list shut, Loop still held: not held, the page shown as it was",
           loop && dn && open && inloop && !held && C.spage[t] == pg0);
        C.step[2].down = C.step[2].held = C.step[2].used = 0;                               /* (the test's own: nothing left held for the blocks after a FAIL) */
        mv(49, 127), mv(50, 127), step(30), mv(50, 0), step(30), mv(49, 0), step(320);     /* Shift + Note: the returns */
        if (c_lo() != FD_NT)
            mv(43, 127), step(20), mv(43, 0), step(20);
        const fd_clip *sc = &P.sclip[0][P.ssel[0] & (FD_NC - 1)];
        const int ss = C.spage[FD_NT] * 16 + 2, on0 = c_step_on(FD_NT, sc, ss);
        fd_midi_in(s3), step(40);
        const int dn2 = C.step[2].down && c_lo() == FD_NT;
        mv(49, 127), step(20), fd_midi_in(s2), step(30), fd_midi_in(s2u), step(30), mv(49, 0), step(30);
        const int open2 = C.ov != 0;
        fd_midi_in(s3u), step(40);
        for (i = 0; i < 3 && C.ov; i++)
            mv(51, 127), step(20), mv(51, 0), step(20);
        printf("     414+: return A's step 3 held %d, the list %d; after: held %d, its step %d (was %d)\n", dn2, open2, C.step[2].down, c_step_on(FD_NT, sc, ss), on0);
        ok("414+: among the returns, return A's step held, Shift + step 2's list, let go while it is open, the list shut: not held, the step as it was",
           dn2 && open2 && !C.step[2].down && c_step_on(FD_NT, sc, ss) == on0);
        C.step[2].down = C.step[2].held = C.step[2].used = 0;
        sm_home();
        said("");
    }

    /* 440 (the design session, found with 414's addendum): a mixer step held (Session Mode: step 1 is track 1's S1, its mute), a Shift + step list
     * opened, the step let go within a hold's time with the list open: let go, no click, track 1's mute as it was. Ordinary first, by the Move's
     * own buttons: a quick click of step 1 with no list mutes track 1, a second (apart from the first) unmutes it */
    {
        const uint8_t s1[4] = {0x09, 0x90, N_STEP0 + 0, 100}, s1u[4] = {0x09, 0x80, N_STEP0 + 0, 0}, s2[4] = {0x09, 0x90, N_STEP0 + 1, 100},
                      s2u[4] = {0x09, 0x80, N_STEP0 + 1, 0};
        int i;
        while (fm1_view() != FM1_V_TRACK)
            button(FM1_B_HOME);
        sm_home();
        mv(50, 127), step(30), mv(50, 0), step(30);                                         /* Session Mode, on CLIP */
        sm_page(SP_CLIP);
        const int m0 = P.t[0].mute, s0 = P.t[0].solo, ses = C.mode == MODE_SESSION && c_mix_steps();
        fd_midi_in(s1), step(40), fd_midi_in(s1u), step(FD_DOUBLE_MS + 100);
        const int m1 = P.t[0].mute;
        fd_midi_in(s1), step(40), fd_midi_in(s1u), step(FD_DOUBLE_MS + 100);
        ok("440: Session Mode, step 1 clicked with no list: track 1 muted, clicked again: unmuted, as before", ses && m1 == !m0 && P.t[0].mute == m0 && P.t[0].solo == s0);
        fd_midi_in(s1), step(40);
        mv(49, 127), step(20), fd_midi_in(s2), step(30), fd_midi_in(s2u), step(30), mv(49, 0), step(30);
        const int open = C.ov != 0;
        fd_midi_in(s1u), step(40);                                                          /* (well within a hold's time of its press) */
        const int mute = P.t[0].mute, solo = P.t[0].solo;
        for (i = 0; i < 3 && C.ov; i++)
            mv(51, 127), step(20), mv(51, 0), step(20);
        printf("     440: step 1 held, Shift + step 2's list %d, step 1 let go with it open: track 1 mute %d -> %d, solo %d -> %d\n", open, m0, mute, s0, solo);
        ok("440: a mixer step held, Shift + step 2's list, the step let go quickly with the list open: no click, track 1's mute and solo as they were",
           open && mute == m0 && solo == s0);
        if (P.t[0].mute != m0)
            c_fm1_cmd(FC_TRACK_MUTE, 0, -1, m0, 0, 0, 0), step(20);
        step(FD_DOUBLE_MS + 100);
        fd_midi_in(s1), step(40), fd_midi_in(s1u), step(FD_DOUBLE_MS + 100);
        const int m2 = P.t[0].mute;
        fd_midi_in(s1), step(40), fd_midi_in(s1u), step(FD_DOUBLE_MS + 100);
        ok("440: .. after it, step 1 clicked with no list still mutes and unmutes track 1", m2 == !m0 && P.t[0].mute == m0);
        sm_home();
        said("");
    }

    /* 442 (the second reader of 411): CHORALROOT's type keys and the track. Tracks 1 and 2 each with CHORALROOT and its layout on. (a) DIM held on
     * track 1 (LOCK on), track 2 chosen by the Move's own track button (no release_all), MIN pressed there: MIN goes to track 2's device, track
     * 1's is let go first and not changed. The other-track case with LOCK on: DIM held on track 1, track 2 chosen, DIM let go: the chord key let
     * go. release_all (PRESETS) with DIM held on track 1 (LOCK off) after track 2 was chosen: let go on track 1. (b) LOCK off, DIM held, the
     * device taken off track 1, DIM let go, the device put back: DIM pressed again goes down in it */
    {
        const int trk0 = C.trk;
        int sl[2] = {-1, -1}, i;
        while (fm1_view() != FM1_V_TRACK)
            button(FM1_B_HOME);
        sm_home();
#define TB(x) (mv(43 - (x), 127), step(30), mv(43 - (x), 0), step(40))                 /* the Move's own track button x (1..4 as 0..3) */
#define LOCK(tk, v) c_fm1_cmd(FC_PARAM_SET, tk, -1, 0, -1, (int)P.t[tk].id_mfx[cr_slot(tk)], (float)(v)), step(20)
#define LAYOUT_ON() do { ev(FM1_EV_BUTTON, FM1_B_SEL, 1, 0), step(400); said(""); for (i = 0; i < 4 && !said("Choral Root"); i++) turn(FM1_E_SELECT, 1); \
                         ev(FM1_EV_BUTTON, FM1_B_SEL, 0, 0), step(20); } while (0)
        for (int t = 1; t >= 0; t--) {
            TB(t);
            c_fm1_cmd(FC_MIDI_FX, t, -1, 1, -1, MZ_CROOT, 0), step(20);
            sl[t] = cr_slot(t);
            LAYOUT_ON();
        }
        const int setup = C.trk == 0 && sl[0] >= 0 && sl[1] >= 0 && P.t[0].mfxp[sl[0]][0] >= 0.5f;
        /* (a) */
        ev(FM1_EV_KEY, 1, 1, 100), step(40);                                               /* DIM on track 1 */
        const int a1 = cr_blob(0), b0 = cr_blob(1);
        TB(1);                                                                              /* track 2, the Move's own button */
        ev(FM1_EV_KEY, 3, 1, 100), step(40);                                               /* MIN on track 2 */
        const int a2 = cr_blob(0), b1 = cr_blob(1);
        ev(FM1_EV_KEY, 3, 0, 0), step(40), ev(FM1_EV_KEY, 1, 0, 0), step(40);
        printf("     442 (a): set up %d; track 1's device %d after DIM, %d after MIN on track 2; track 2's %d -> %d; chord keys held after %d\n", setup, a1, a2, b0, b1, C.cr_down);
        ok("442 (a): DIM held on track 1, track 2 chosen by the Move's button, MIN there: MIN in track 2's device, track 1's not changed",
           setup && C.trk == 1 && a2 == a1 && (b1 & 2) && !(b0 & 2) && !C.cr_down);       /* (LOCK on: MIN takes the other type's place) */
        ev(FM1_EV_KEY, 5, 1, 100), step(40), ev(FM1_EV_KEY, 5, 0, 0), step(40);            /* (MAJ back on track 2) */
        /* the other-track case, LOCK on */
        TB(0);
        ev(FM1_EV_KEY, 1, 1, 100), step(40);
        const int c1 = cr_blob(0);
        TB(1);
        ev(FM1_EV_KEY, 1, 0, 0), step(40);
        ok("442: LOCK on, DIM held on track 1, track 2 chosen, DIM let go: the Move's chord key let go, track 1's chord type as the press left it",
           !C.cr_down && cr_blob(0) == c1);
        TB(0);
        ev(FM1_EV_KEY, 1, 1, 100), step(40), ev(FM1_EV_KEY, 1, 0, 0), step(40);            /* (DIM back) */
        /* release_all, LOCK off */
        LOCK(0, 0);
        ev(FM1_EV_KEY, 1, 1, 100), step(40);
        const int r1 = cr_blob(0) & 1;
        TB(1);
        turn(FM1_E_PRESETS, 1);                                                             /* PRESETS: release_all, then track 3 */
        const int r2 = cr_blob(0) & 1;
        ev(FM1_EV_KEY, 1, 0, 0), step(40);
        printf("     442: LOCK off, DIM down on track 1 %d; after track 2 and PRESETS (release_all) %d\n", r1, r2);
        ok("442: LOCK off, DIM held on track 1, track 2 chosen, PRESETS (release_all): DIM let go on track 1", r1 == 1 && r2 == 0 && !C.cr_down);
        /* (b) */
        TB(0);
        ev(FM1_EV_KEY, 1, 1, 100), step(40);
        const int d1 = cr_blob(0) & 1;
        c_fm1_cmd(FC_MIDI_FX, 0, -1, 0, cr_slot(0), 0, 0), step(20);                         /* CHORALROOT taken off track 1 */
        ev(FM1_EV_KEY, 1, 0, 0), step(40);
        c_fm1_cmd(FC_MIDI_FX, 0, -1, 1, -1, MZ_CROOT, 0), step(20);                       /* .. and put back */
        LOCK(0, 0);
        ev(FM1_EV_KEY, 1, 1, 100), step(40);
        const int d2 = cr_blob(0) & 1;
        ev(FM1_EV_KEY, 1, 0, 0), step(40);
        printf("     442 (b): DIM down %d; the device taken off, DIM let go, put back, DIM pressed: down %d, let go %d\n", d1, d2, cr_blob(0) & 1);
        ok("442 (b): LOCK off, DIM held, CHORALROOT taken off and put back, DIM pressed again: down in it, then up", d1 == 1 && d2 == 1 && (cr_blob(0) & 1) == 0);
        for (int t = 0; t < 2; t++)
            while (cr_slot(t) >= 0)
                c_fm1_cmd(FC_MIDI_FX, t, -1, 0, cr_slot(t), 0, 0), step(20);
        fd_test_cmd(FC_TRACK_CHOOSE, -1, -1, trk0, 0), step(30);
#undef TB
#undef LOCK
#undef LAYOUT_ON
        said("");
    }

    /* 443 (the second reader): a GLO press used for an FM-1 combo is a used Shift press: it never counts toward the double click that latches the
     * Move's Shift. Undo, undo by quick GLO + F1 twice, then redo, redo by GLO + F2: no latch. A real double click of GLO alone still latches */
    {
        while (fm1_view() != FM1_V_TRACK)
            button(FM1_B_HOME);
        sm_home();
        step(FD_DOUBLE_MS + FD_HOLD_MS + 100);
#define GLO_F(b) (ev(FM1_EV_BUTTON, FM1_B_GLO, 1, 0), step(20), ev(FM1_EV_BUTTON, b, 1, 0), step(20), ev(FM1_EV_BUTTON, b, 0, 0), step(20), \
                  ev(FM1_EV_BUTTON, FM1_B_GLO, 0, 0), step(40))
        GLO_F(FM1_B_OCTDN), GLO_F(FM1_B_OCTDN);
        const int l1 = C.shift_latch;
        step(FD_DOUBLE_MS + FD_HOLD_MS + 100);
        GLO_F(FM1_B_OCTUP), GLO_F(FM1_B_OCTUP);
        const int l2 = C.shift_latch;
        if (C.shift_latch)
            mv(49, 127), step(20), mv(49, 0), step(30);
        step(FD_DOUBLE_MS + FD_HOLD_MS + 100);
        printf("     443: Shift latched after undo, undo %d; after redo, redo %d\n", l1, l2);
        ok("443: undo, undo (quick GLO + F1 twice), redo, redo (GLO + F2): the Move's Shift never latched", !l1 && !l2);
        ev(FM1_EV_BUTTON, FM1_B_GLO, 1, 0), step(20), ev(FM1_EV_BUTTON, FM1_B_GLO, 0, 0), step(60);
        ev(FM1_EV_BUTTON, FM1_B_GLO, 1, 0), step(20), ev(FM1_EV_BUTTON, FM1_B_GLO, 0, 0), step(30);
        const int l3 = C.shift_latch;
        if (C.shift_latch)
            ev(FM1_EV_BUTTON, FM1_B_GLO, 1, 0), step(20), ev(FM1_EV_BUTTON, FM1_B_GLO, 0, 0), step(30);
        ok("443: a double click of GLO alone latches the Move's Shift; a press of GLO lets it go", l3 && !C.shift_latch);
#undef GLO_F
        step(FD_DOUBLE_MS + FD_HOLD_MS + 100);
        said("");
    }

    /* 412's two BROWSE callers, each on its own (the second reader): among the returns, a step of return A held by a white key. Entering BROWSE on a
     * refused tab (SYNTHS) opens no list and lets no step go; PRESETS on in BROWSE through KITS (refused: none let go) onto FX (a list opens):
     * the step let go there, not toggled. Then entering BROWSE on FX (a list opens): let go at once, not toggled */
    {
        int i;
        while (fm1_view() != FM1_V_TRACK)
            button(FM1_B_HOME);
        sm_home();
        mv(49, 127), mv(50, 127), step(30), mv(50, 0), step(30), mv(49, 0), step(320);     /* Shift + Note: the returns */
        if (c_lo() != FD_NT)
            mv(43, 127), step(20), mv(43, 0), step(20);
        const fd_clip *sc = &P.sclip[0][P.ssel[0] & (FD_NC - 1)];
        const int ss = C.spage[FD_NT] * 16 + 2;
        button(FM1_B_SAVE), said("");                                                       /* (BROWSE's tab to SYNTHS, nothing held) */
        for (i = 0; i < 6 && !said("Synths"); i++)
            turn(FM1_E_PRESETS, 1);
        for (i = 0; i < 3 && C.ov; i++)
            mv(51, 127), step(20), mv(51, 0), step(20);
        button(FM1_B_HOME);
        const int on0 = c_step_on(FD_NT, sc, ss);
        ev(FM1_EV_KEY, WHITE[2], 1, 100), step(40);
        const int h0 = c_held_steps(0);
        button(FM1_B_SAVE);                                                                 /* entering BROWSE on SYNTHS: refused */
        const int none1 = !C.ov && c_held_steps(0) == 1;
        turn(FM1_E_PRESETS, 1);                                                             /* KITS: refused */
        const int none2 = !C.ov && c_held_steps(0) == 1;
        turn(FM1_E_PRESETS, 1);                                                             /* FX: return A's effects list */
        const int open = C.ov != 0, gone = c_held_steps(0) == 0;
        ev(FM1_EV_KEY, WHITE[2], 0, 0), step(40);
        for (i = 0; i < 3 && C.ov; i++)
            mv(51, 127), step(20), mv(51, 0), step(20);
        const int on1 = c_step_on(FD_NT, sc, ss);
        printf("     412 BROWSE: return A's step held %d; entering on SYNTHS: none let go %d; KITS: %d; FX's list %d, let go %d; the step %d (was %d)\n",
               h0, none1, none2, open, gone, on1, on0);
        ok("412: BROWSE entered on a refused tab, and PRESETS onto another refused one: no list, the held step not let go", h0 == 1 && none1 && none2);
        ok("412: .. PRESETS on onto FX: its list opens, the held step let go there, not toggled", open && gone && on1 == on0);
        button(FM1_B_HOME);
        ev(FM1_EV_KEY, WHITE[2], 1, 100), step(40);
        const int h1 = c_held_steps(0);
        button(FM1_B_SAVE);                                                                 /* entering BROWSE on FX */
        const int open2 = C.ov != 0, gone2 = c_held_steps(0) == 0;
        ev(FM1_EV_KEY, WHITE[2], 0, 0), step(40);
        for (i = 0; i < 3 && C.ov; i++)
            mv(51, 127), step(20), mv(51, 0), step(20);
        ok("412: BROWSE entered on FX with a step held: its list opens, the step let go at once, not toggled", h1 == 1 && open2 && gone2 && c_step_on(FD_NT, sc, ss) == on0);
        button(FM1_B_HOME);
        sm_home();
        said("");
    }

    /* 477: a gesture of the FM-1 whose command is refused as REC_BUSY (a page's REC_CLIP recording into the clip) says that once and nothing of
     * success, as the Move's own (465, 470). A melodic track's clip with a chord of two on step 5 and a note on step 7: first a plain clip
     * (the words as at 10d28f3), then the same clip being recorded into by a REC_CLIP sent as a page sends it. Then g_hush and g_ev at 0
     * after every event, the FM-1's, a forwarded one and the Move's alone, and the Move's knob still once a second */
    {
        static const char BUSY[] = "That clip is being recorded";
#define N477(s) count477(w477, s)
        int mt = -1, kt = -1;
        for (int i = 0; i < FD_NT; i++) {
            if (mt < 0 && P.t[i].type == TY_SYNTH)
                mt = i;
            if (kt < 0 && P.t[i].type == TY_KIT)
                kt = i;
        }
        for (int rec = 0; rec < 2; rec++) {
            int r[9] = {0}, quiet[9] = {0}, same[9] = {0}, hush0 = 1;
            button(FM1_B_HOME), sm_home();
            fd_test_cmd(FC_TRACK_CHOOSE, -1, -1, mt, 0), step(40);
            int c = -1;
            for (int i = 8; i < FD_NC && c < 0; i++)                       /* an empty slot each round */
                if (!P.t[mt].clip[i].used && !P.t[mt].clip[i].nn)
                    c = i;
            if (rec)
                ok("477: REC_CLIP sent as a page sends it, into an empty slot", fd_test_cmd(FC_REC_CLIP, mt, c, 0, 0) && q_rec_clip(mt) == c);
            fd_clip *cl = &P.t[mt].clip[c];
            cl->used = 1, P.t[mt].clip_sel = (uint8_t)c, C.spage[mt] = 0;     /* (the test's own: the clip chosen, its chord put as the recording would) */
            m_note_add(cl, 4, 60, 100, FD_SUB, 0), m_note_add(cl, 4, 64, 100, FD_SUB, 0), m_note_add(cl, 6, 62, 100, FD_SUB, 0);
            const int nn0 = cl->nn;
            int idx[FD_CHORD];
#define NOTES_SAME() (cl->nn == nn0 && m_step_notes(cl, 4, idx) == 2 && m_step_notes(cl, 6, idx) == 1)
            button(FM1_B_SEQ);
            for (int i = 0; i < 4 && !said("NOTES:"); i++)
                turn(FM1_E_SELECT, 1);
            step(1100), said("");
            /* (1) a step held, NOTES K1: the chord's lowest */
            ev(FM1_EV_KEY, WHITE[4], 1, 100), step(400), said("");
            turn(FM1_E_K1, 1), take477();
            r[0] = N477(BUSY), quiet[0] = !strstr(w477, "Lowest note"), same[0] = c_held_steps(0) == 1;
            hush0 &= !c_fm1_hush();
            if (!rec)
                turn(FM1_E_K1, -1), said("");
            /* (2) K2 down past the lowest: note 2 out */
            step(1100), turn(FM1_E_K2, -10), take477();
            r[1] = N477(BUSY), quiet[1] = !strstr(w477, "out"), same[1] = c_held_steps(0) == 1;
            if (!rec)
                turn(FM1_E_K2, 4), said("");
            /* (3) K2 up: note 2 moved */
            step(1100), turn(FM1_E_K2, 1), take477();
            r[2] = N477(BUSY), quiet[2] = !strstr(w477, "Note 2:"), same[2] = c_held_steps(0) == 1;
            if (!rec)
                turn(FM1_E_K2, -1), said("");
            /* (4) B11 with the step held: its locks gone */
            step(1100);
            ev(FM1_EV_KEY, 25, 1, 100), step(40), ev(FM1_EV_KEY, 25, 0, 0), step(40), take477();
            r[3] = N477(BUSY), quiet[3] = !strstr(w477, "reset") && !strstr(w477, "Keys"), same[3] = c_held_steps(0) == 1;
            /* (5) steps 7 and 5 held (in that order: a later step pressed with one held is the held one's length, the Move's 7.2), then a
             * black key: a scale note on both */
            step(1100);
            ev(FM1_EV_KEY, WHITE[4], 0, 0), step(400);
            ev(FM1_EV_KEY, WHITE[6], 1, 100), step(400), ev(FM1_EV_KEY, WHITE[4], 1, 100), step(400), said("");
            ev(FM1_EV_KEY, BLACK[0], 1, 100), step(20), take477();
            ev(FM1_EV_KEY, BLACK[0], 0, 0), step(20);
            r[4] = N477(BUSY), quiet[4] = !strstr(w477, "on step"), same[4] = c_held_steps(0) == 2;
            if (!rec)
                ev(FM1_EV_KEY, BLACK[0], 1, 100), step(20), ev(FM1_EV_KEY, BLACK[0], 0, 0), step(20);     /* (toggled back) */
            ev(FM1_EV_KEY, WHITE[6], 0, 0), step(40);
            ev(FM1_EV_KEY, WHITE[4], 0, 0), step(400);
            const int after5 = NOTES_SAME() && c_held_steps(0) == 0;
            said("");
            /* (6) the STEP bank, a step held, K2 (velocity) three clicks in one turn, then one more a second later */
            for (int i = 0; i < 4 && !said("STEP:"); i++)
                turn(FM1_E_SELECT, 1);
            ev(FM1_EV_KEY, WHITE[4], 1, 100), step(400), said("");
            step(1100), turn(FM1_E_K2, 1), turn(FM1_E_K2, 1), turn(FM1_E_K2, 1), take477();
            r[5] = N477(BUSY), quiet[5] = rec ? N477(" | ") == 1 : !!strstr(w477, "Velocity: "), same[5] = c_held_steps(0) == 1;
            step(1100), turn(FM1_E_K2, 1), take477();
            const int again6 = rec ? N477(BUSY) == 1 && N477(" | ") == 1 : !N477(BUSY);
            if (!rec)
                turn(FM1_E_K2, -4), said("");
            ev(FM1_EV_KEY, WHITE[4], 0, 0), step(400);
            /* (7) a step quick-clicked (forwarded to the Move's own step): the Move's rule, and nothing held after it */
            said("");
            key_tap(WHITE[9]), take477();
            r[6] = N477(BUSY), quiet[6] = !strstr(w477, "Step 10 on"), same[6] = (m_step_notes(cl, 9, idx) == 0) == rec && c_held_steps(0) == 0;
            hush0 &= !c_fm1_hush();
            if (!rec && m_step_notes(cl, 9, idx))
                key_tap(WHITE[9]), said("");
            /* (8) TRANSPORT's swing knob (K2): the clip's SWING function */
            button(FM1_B_ARP), step(1100), said("");
            turn(FM1_E_K2, 1), take477();
            r[7] = N477(BUSY), quiet[7] = !strstr(w477, "Swing"), same[7] = 1;
            hush0 &= !c_fm1_hush();
            const int sw = rec ? cl->nf == 0 : cl->nf == 1;
            /* (9) a kit's lane (LANE bank, K1: its length): three clicks in one turn */
            {
                button(FM1_B_HOME), sm_home();
                fd_test_cmd(FC_TRACK_CHOOSE, -1, -1, kt, 0), step(40);
                int kc = -1;
                for (int i = 8; i < FD_NC && kc < 0; i++)
                    if (!P.t[kt].clip[i].used && !P.t[kt].clip[i].nn)
                        kc = i;
                if (rec)
                    fd_test_cmd(FC_REC_CLIP, kt, kc, 0, 0);
                P.t[kt].clip[kc].used = 1, P.t[kt].clip_sel = (uint8_t)kc;
                const int pad = P.t[kt].pad_sel & (FD_NLANE - 1), len0 = P.t[kt].clip[kc].lane[pad].len;
                button(FM1_B_SEQ);
                for (int i = 0; i < 4 && !said("LANE, pad"); i++)
                    turn(FM1_E_SELECT, 1);
                step(1100), said("");
                turn(FM1_E_K1, 1), turn(FM1_E_K1, 1), turn(FM1_E_K1, 1), take477();
                r[8] = N477(BUSY), quiet[8] = rec ? N477(" | ") == 1 : N477(" | ") >= 1, same[8] = rec ? P.t[kt].clip[kc].lane[pad].len == len0 : 1;
                if (rec)
                    q_rec_cut(kt, 0);
                button(FM1_B_HOME), sm_home();
                fd_test_cmd(FC_TRACK_CHOOSE, -1, -1, mt, 0), step(40);
            }
            printf("     477 %s: refusals said (NOTES K1, K2 out, K2 up, B11, black key, STEP K2 x3, a quick click, swing, a lane x3) %d %d %d %d %d %d %d %d %d;"
                   " no word of success %d %d %d %d %d %d %d %d %d; held steps as they were %d %d %d %d %d %d %d %d %d; the notes after 5 %d;"
                   " K2 a second later %d; swing's function %d; g_hush 0 after %d\n",
                   rec ? "with REC_CLIP" : "no REC_CLIP", r[0], r[1], r[2], r[3], r[4], r[5], r[6], r[7], r[8], quiet[0], quiet[1], quiet[2], quiet[3],
                   quiet[4], quiet[5], quiet[6], quiet[7], quiet[8], same[0], same[1], same[2], same[3], same[4], same[5], same[6], same[7], same[8],
                   after5, again6, sw, hush0);
            if (rec) {
                int all = 1;
                for (int i = 0; i < 9; i++)
                    all &= r[i] == 1 && quiet[i] && same[i];
                ok("477: with REC_CLIP each FM-1 gesture says the refusal exactly once and no word of success, its held steps and the clip as they were;"
                   " a knob says it once in a second and nothing else", all && after5 && again6 && sw);
                ok("477: g_hush 0 after every FM-1 event, a forwarded one too", hush0);
                /* g_ev 0 after them: a refused command outside any event is said each time, never held (a later timer's words are not held) */
                said("");
                c_fm1_cmd(FC_NOTE_TOGGLE, mt, c, 10, 60, 0, 0), c_fm1_cmd(FC_NOTE_TOGGLE, mt, c, 10, 60, 0, 0), take477();
                const int out_fm1 = N477(BUSY) == 2 && !c_fm1_hush();
                /* the Move alone: a quick click on its own step (c_midi alone), then the same outside any event */
                const uint8_t a[4] = {0x09, 0x90, N_STEP0 + 11, 100}, b[4] = {0x09, 0x80, N_STEP0 + 11, 0};
                fd_midi_in(a), step(40), fd_midi_in(b), step(400), take477();
                const int mv_once = N477(BUSY) == 1 && !c_fm1_hush();
                c_fm1_cmd(FC_NOTE_TOGGLE, mt, c, 10, 60, 0, 0), c_fm1_cmd(FC_NOTE_TOGGLE, mt, c, 10, 60, 0, 0), take477();
                const int out_mv = N477(BUSY) == 2 && !c_fm1_hush();
                /* the Move's knob 1 with its step held: its REC_BUSY at most once a second, as 470 has it */
                const uint8_t h[4] = {0x09, 0x90, N_STEP0 + 4, 100}, u[4] = {0x09, 0x80, N_STEP0 + 4, 0};
                fd_midi_in(h), step(400), said("");
                mv(CC_KNOB1, 1), step(20), mv(CC_KNOB1, 1), step(20), mv(CC_KNOB1, 1), step(20), take477();
                const int k1 = N477(BUSY);
                step(1100), mv(CC_KNOB1, 1), step(20), take477();
                const int k2 = N477(BUSY);
                fd_midi_in(u), step(400), said("");
                printf("     477 outside any event, after the FM-1's: said %d; the Move's quick click said once %d, then outside: said %d; the Move's knob"
                       " three clicks %d refusal(s), a second later %d, held 0 %d\n", out_fm1, mv_once, out_mv, k1, k2, !c_fm1_hush());
                ok("477: after an FM-1 event g_ev is 0: a refusal outside any event is said every time", out_fm1);
                ok("477: the Move alone as before: its quick click says it once, c_midi ends with g_ev and g_hush 0, its knob once a second",
                   mv_once && out_mv && k1 == 1 && k2 == 1 && !c_fm1_hush());
                q_rec_cut(mt, 1);
            } else {
                int all = 1;
                for (int i = 0; i < 9; i++)
                    all &= r[i] == 0 && (i == 8 ? quiet[i] : !quiet[i]);
                ok("477: with no REC_CLIP the same gestures say what they did, as at 10d28f3", all && again6 && sw && NOTES_SAME());
            }
#undef NOTES_SAME
            button(FM1_B_HOME), sm_home();
            said("");
        }
#undef N477
    }

    /* the link drops with a key held: everything let go, said */
    ev(FM1_EV_KEY, WHITE[6], 1, 100), step(50);
    fd_fm1_linked(0);
    step(400);
    ok("dropped: said", said("FM-1 lost"));
    ok("dropped: no step held", c_held_steps(0) == 0);

    printf(failed ? "fm1test: %d FAILED\n" : "fm1test: all passed\n", failed);
    return failed != 0;
}
