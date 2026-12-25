/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* The FM-1 control surface (core/fm1.h). The look is the page's (docs/DESIGN-LOOK.md): flat blocks of colour on dark
 * rounded panels, a panel's name top left in Silkscreen, pictures in darker wells, knobs as a cap and a coloured arc,
 * off a dark block and on a block of colour, white for now. The screen is 120 x 120 of the page's dots, each 2 x 2 of
 * the FM-1's pixels. docs/mockups/fm1/gen_fm1_screens.py is the drawing this follows dot for dot.
 *
 * What the controls do (the owner's map): where the FM-1 has a control the Move has, it is that control, fed to the
 * Move's own handler (c_midi), so a step held, a lock, a knob's card and its words are the Move's. What the Move has no
 * control for (eight track keys, scenes on keys, the mixer's knobs) is the command the page would send. */
#include "fm1.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cmd.h"
#include "core.h"
#include "ctl.h"
#include "font5.h"
#include "fm1_silk.h"
#include "gfx.h"

/* A gesture of the FM-1 whose command the engine refuses as REC_BUSY (a page's REC_CLIP recording into the clip) says that once and nothing
 * of success, as the Move's own (465, 470): after it, the rest of the event's words are held back (c_fm1_ev, c_fm1_hush; docs/M0-AUDIT.md 477) */
#define say(...) (c_fm1_hush() ? (void)0 : (say)(__VA_ARGS__))

#define G 120                           /* the page's dots across and down */

/* ------------------------------------------------------------------ the page's colours (web/js/main.js) */
#define RGB(h) FM1_RGB(h)                /* with the FM-1's own contrast (fm1.h) */
static const uint16_t INK = RGB(0xeae6d4), PAPER = RGB(0x0f1219), PANEL = RGB(0x1a1e2a), WELL = RGB(0x0b0d13),
                      OFF = RGB(0x2c3242), REC = RGB(0xef4b3f), GREY = RGB(0x3a4256), DIM = RGB(0x9aa1b5);
#define ORANGE RGB(0xf07a28)
#define YELLOW RGB(0xf2d22e)
#define GREEN RGB(0x4bd26b)
#define CYAN RGB(0x2cc6d2)

/* a track's colour: its own, as the Move's lights and the page have it (m_track_rgb, docs/M0-AUDIT.md 549) */
static uint32_t trk_hex(int t)
{
    const uint8_t *c = m_track_rgb(t);
    return (uint32_t)c[0] << 16 | (uint32_t)c[1] << 8 | c[2];
}
static uint16_t trk_col(int t) { return RGB(trk_hex(t)); }
/* STEPS among the returns (BETA-18-REVIEW-3 U5, docs/M0-AUDIT.md 328): the steps shown and edited are the lane owner's (c_lo: the chosen
 * track, or a return or the master wherever the Move shows its steps), its clip c_clip(), exactly as the Move's steps are; never P.t
 * indexed with FD_NT + s. A return's step plays no note: its pitch and velocity are dark and refused in the Move's words */
static const uint32_t SX_HEX[3] = {0x7aa5d8, 0xb29cf5, 0xeae6d4};     /* return A, return B, the master: the Move's own (core/leds.c SX_RGB) */
static uint32_t lo_hex(int lo) { return lo >= FD_NT ? SX_HEX[(lo - FD_NT) % 3] : trk_hex(lo); }
static int lo_kit(int lo) { return lo < FD_NT && P.t[lo].type == TY_KIT; }
static float lo_meter(int lo) { return lo < FD_NT ? d_meter(lo) : lo >= FD_NT + 2 ? d_meter(FD_NT) : x_ret_meter(lo - FD_NT); }
static const char *lo_name(int lo) { static const char *const N[3] = {"RETURN A", "RETURN B", "MASTER"}; return N[(lo - FD_NT) % 3]; }
static const char *lo_say(int lo) { static const char *const N[3] = {"Return A", "Return B", "Master"}; return N[(lo - FD_NT) % 3]; }
static int lo_dark(int l);                              /* (below: a lane a return's step has none of) */
static void lo_no(int l);
/* Whose this view is now (BETA-18-REVIEW-4 Y, docs/M0-AUDIT.md 340): the lane owner, as the Move's own controls take it (c_lo): the
 * chosen track, or a return or the master among the returns or on its mixer page. A view's drawing and every press of it ask this
 * one function, never C.trk alone; and no press leaves the returns before it acts (note_mode) */
static int fm1_lo(void) { return c_lo(); }
static int fm1_sx(void) { const int lo = fm1_lo(); return lo >= FD_NT ? (lo - FD_NT) % 3 : -1; }     /* a return's (0, 1) or the master's (2) view; -1: a track's */
static uint16_t mix565(uint32_t a, uint32_t b, float f)   /* a toward b by f */
{
    uint32_t r = (uint32_t)lroundf((float)((a >> 16) & 255) * (1 - f) + (float)((b >> 16) & 255) * f);
    uint32_t g = (uint32_t)lroundf((float)((a >> 8) & 255) * (1 - f) + (float)((b >> 8) & 255) * f);
    uint32_t bl = (uint32_t)lroundf((float)(a & 255) * (1 - f) + (float)(b & 255) * f);
    return RGB(r << 16 | g << 8 | bl);
}

/* ------------------------------------------------------------------ the canvas and the page's shapes (main.js) */
static uint16_t S[G][G];

static void rect(int x, int y, int w, int h, uint16_t c)
{
    for (int j = y < 0 ? 0 : y; j < y + h && j < G; j++)
        for (int i = x < 0 ? 0 : x; i < x + w && i < G; i++)
            S[j][i] = c;
}
static void px(int x, int y, uint16_t c)
{
    if (x >= 0 && x < G && y >= 0 && y < G)
        S[y][x] = c;
}
static void box(int x, int y, int w, int h, uint16_t c)
{
    const int r = w >= 5 && h >= 5;
    rect(x + r, y, w - 2 * r, 1, c), rect(x + r, y + h - 1, w - 2 * r, 1, c);
    rect(x, y + r, 1, h - 2 * r, c), rect(x + w - 1, y + r, 1, h - 2 * r, c);
}
static void fillr(int x, int y, int w, int h, uint16_t c)
{
    if (w < 5 || h < 5) {
        rect(x, y, w, h, c);
        return;
    }
    rect(x + 1, y, w - 2, h, c), rect(x, y + 1, w, h - 2, c);
}
static void slab(int x, int y, int w, int h, uint16_t c)
{
    if (w < 7 || h < 7) {
        fillr(x, y, w, h, c);
        return;
    }
    rect(x + 2, y, w - 4, 1, c), rect(x + 1, y + 1, w - 2, 1, c), rect(x, y + 2, w, h - 4, c);
    rect(x + 1, y + h - 2, w - 2, 1, c), rect(x + 2, y + h - 1, w - 4, 1, c);
}
static void rim(int x, int y, int w, int h, uint16_t c)
{
    if (w < 7 || h < 7) {
        box(x, y, w, h, c);
        return;
    }
    rect(x + 2, y, w - 4, 1, c), rect(x + 2, y + h - 1, w - 4, 1, c), rect(x, y + 2, 1, h - 4, c), rect(x + w - 1, y + 2, 1, h - 4, c);
    px(x + 1, y + 1, c), px(x + w - 2, y + 1, c), px(x + 1, y + h - 2, c), px(x + w - 2, y + h - 2, c);
}
static void panel(int x, int y, int w, int h, uint16_t edge) { slab(x, y, w, h, PANEL), rim(x, y, w, h, edge); }
static void well(int x, int y, int w, int h, uint16_t edge) { fillr(x, y, w, h, WELL), box(x, y, w, h, edge); }
static void chip(int x, int y, float v)                 /* the six segments: how loud the sound passing is */
{
    const int lit = (int)lroundf(fmaxf(0, fminf(1, v)) * 6);
    const uint16_t seg[6] = {ORANGE, ORANGE, YELLOW, YELLOW, CYAN, CYAN};
    fillr(x, y, 21, 9, WELL), box(x, y, 21, 9, GREY);
    for (int i = 0; i < 6; i++)
        rect(x + 2 + i * 3, y + 2, 2, 5, i < lit ? seg[i] : OFF);
}
static void knob(int x, int y, float v, uint16_t hue)  /* main.js knob(), 13 dots: a cap and its arc */
{
    const int n = 13, q = (int)lroundf(fmaxf(0, fminf(1, v)) * 54);
    const float r = (n - 1) / 2.0f, out = r + 0.6f, inn = r - 0.9f, capR = inn - 1.3f;
    for (int py = 0; py < n; py++)
        for (int pxx = 0; pxx < n; pxx++) {
            const float dx = (float)pxx - r, dy = (float)py - r, d = hypotf(dx, dy);
            const float deg = atan2f(dx, -dy) * 180.0f / 3.14159265f;
            if (d > out)
                continue;
            if (d <= capR)
                px(x + pxx, y + py, d > capR - 1.1f ? GREY : OFF);
            else if (d >= inn && deg >= -140 && deg <= 140)
                px(x + pxx, y + py, (deg + 135) / 270 <= (float)q / 54 + 0.02f && q > 0 ? hue : GREY);
        }
    const float ang = (-135.0f + 270.0f * (float)q / 54) * 3.14159265f / 180.0f;
    for (float t = 0.5f; t <= capR - 0.9f; t += 0.5f)
        px(x + (int)lroundf(r + t * sinf(ang)), y + (int)lroundf(r - t * cosf(ang)), hue);
}
static void meter(int x, int y, int w, int h, float v)
{
    const int n = (h - 2) / 3 < 1 ? 1 : (h - 2) / 3, lit = (int)lroundf(fmaxf(0, fminf(1, v)) * (float)n);
    rect(x, y, w, h, WELL);
    for (int i = 0; i < n; i++) {
        const float f = (float)i / (float)n;
        rect(x + 1, y + h - 3 - i * 3, w - 2, 2, i >= lit ? OFF : f > 0.86f ? REC : f > 0.62f ? YELLOW : GREEN);
    }
}

/* ------------------------------------------------------------------ the page's two faces */
/* SANS: the 5 x 7 as the page has it, each letter as wide as it is, the figures all one width; SILK: Silkscreen */
static const char *const SANS5[4][2] = {{"I", "..#.. ..#.. ..#.. ..#.. ..#.. ..#.. ..#.."},
                                        {"J", "....# ....# ....# ....# ....# #...# .###."},
                                        {"T", "##### ..#.. ..#.. ..#.. ..#.. ..#.. ..#.."},
                                        {"1", "..#.. .##.. ..#.. ..#.. ..#.. ..#.. ..#.."}};
static uint8_t sans_col[95][5], sans_w[95];
static void faces_init(void)
{
    static int done;
    if (done)
        return;
    done = 1;
    for (int i = 0; i < 95; i++) {
        uint8_t g[5];
        memcpy(g, FD_FONT5[i], 5);
        for (int k = 0; k < 4; k++)
            if (SANS5[k][0][0] == (char)(i + 32))
                for (int cx = 0; cx < 5; cx++) {
                    g[cx] = 0;
                    for (int y = 0; y < 7; y++)
                        if (SANS5[k][1][y * 6 + cx] == '#')
                            g[cx] |= (uint8_t)(1 << y);
                }
        if (i == 0) {
            sans_w[i] = 3, memset(sans_col[i], 0, 5);
            continue;
        }
        if (i >= 16 && i <= 25) {
            sans_w[i] = 5, memcpy(sans_col[i], g, 5);
            continue;
        }
        int a = 0, e = 4;
        while (a < 4 && !g[a])
            a++;
        while (e > a && !g[e])
            e--;
        sans_w[i] = (uint8_t)(e - a + 1);
        memcpy(sans_col[i], g + a, (size_t)(e - a + 1));
    }
}
enum { F_SANS, F_SILK };
static int up(int ch) { return ch >= 'a' && ch <= 'z' ? ch - 32 : ch; }
static int glyph(int face, int ch, const uint8_t **cols)
{
    const int i = up(ch) - 32;
    if (i < 0 || i >= 95) {
        *cols = sans_col[0];
        return 3;
    }
    if (face == F_SILK) {
        *cols = FM1_SILK + FM1_SILK_AT[i];
        return FM1_SILK_AT[i + 1] - FM1_SILK_AT[i];
    }
    *cols = sans_col[i];
    return sans_w[i];
}
static int text(int x, int y, const char *s, uint16_t c, int face, int k)
{
    for (; *s; s++) {
        const uint8_t *cols;
        const int n = glyph(face, (unsigned char)*s, &cols);
        for (int cx = 0; cx < n; cx++)
            for (int by = 0; by < 8; by++)
                if (cols[cx] >> by & 1)
                    rect(x + cx * k, y + by * k, k, k, c);
        x += (n + 1) * k;
    }
    return x;
}
static int tw(const char *s, int face, int k)
{
    int w = 0;
    if (!*s)
        return 0;
    for (; *s; s++) {
        const uint8_t *cols;
        w += glyph(face, (unsigned char)*s, &cols) + 1;
    }
    return (w - (face == F_SILK ? 2 : 1)) * k;
}
static void text_r(int xr, int y, const char *s, uint16_t c, int face) { text(xr - tw(s, face, 1), y, s, c, face, 1); }
static void text_c(int xc, int y, const char *s, uint16_t c, int face) { text(xc - tw(s, face, 1) / 2, y, s, c, face, 1); }
/* words cut to a width */
static void fit(char *s, int w, int face)
{
    while (*s && tw(s, face, 1) > w)
        s[strlen(s) - 1] = 0;
}
static void button(int x, int y, int w, int h, const char *label, int on, uint16_t hue)
{
    fillr(x, y, w, h, on ? hue : OFF);
    text_c(x + w / 2, y + (h - 7) / 2, label, on ? PAPER : hue, F_SILK);
}

/* ------------------------------------------------------------------ the surface's own state */
/* the layouts SEL gives the keys (round 2): a track's own, kept with it */
enum { LAY_NONE, LAY_CHROM, LAY_DRUM, LAY_CROOT, LAY_N };
static const char *const LAY_NAME[LAY_N] = {"DEFAULT", "CHROMATIC", "DRUM 16", "CHORAL ROOT"};
static const char *const LAY_SAY[LAY_N] = {"Default", "Chromatic", "Drum 16", "Choral Root"};

static struct {
    int linked, view, half, scene_top, oct, vel_fixed, tab, last_knob;
    int shift_down, shift_map;
    uint32_t shift_t, now;
    uint8_t btn[FM1_NB], key[27];
    int8_t key_pitch[27];
    int8_t key_trk[27];                 /* the track a key's note began on: its release ends it there (Y4, 340) */
    int held_trk;                       /* a track key held: one more than the track; 0 none */
    /* round 2 (docs/mockups/fm1, the owner's answers of 13 December 2026) */
    int keys_on;                        /* B11 clicked: the white keys a keyboard in the scale, in every view */
    uint32_t bt[FM1_NB], kt[27];        /* when each button, each key went down */
    uint8_t bused[FM1_NB], kused[27];   /* it did something while held: its let-go is not a click */
    int copy_sent, del_sent;            /* the Move's Copy / Delete held for F1 / F2 */
    int copied_dev;                     /* F1 held: a device copied in this hold */
    int del_dv;                         /* F2: the device a first press asked to delete (one more than it; 0 none) */
    uint32_t del_t;
    uint32_t tap_t[8];                  /* MIX: a track key's last tap (a second within 300 ms solos) */
    int dkey;                           /* a device's black key held: one more than its dv */
    struct { int on, mode, spg, mixer, tset, sview, bank, from; } fxw;   /* (from: where the mixer was opened from, with it: 414) */       /* the Move as it was when FX was entered: put back on leaving it (F6, 375) */
    uint16_t wstep;                     /* the white keys whose press went to the Move as a step's: their release goes there too, whatever is shown (F3, 372) */
    int dkb;                            /* .. and which black key it is: its release clears what its press set, wherever key + SELECT moved the device (F2, 371) */
    int dagain, dused;                  /* .. it was the chosen one already (its next page, on the release); something done while held */
    int dlist;                          /* .. and a list opened from it: 1 what can replace it (ALGORITHM), 2 its presets (PRESETS) */
    int layout[FD_NT], lay_on[FD_NT];   /* each track's layout, and whether it is on */
    int pick;                           /* SEL held: the layout pointed at */
    uint8_t cr_phys, cr_sent;           /* CHORALROOT's type keys held on the keys, and those it was told of */
    int cr_root;                        /* the root played last, for the chord's name */
    uint32_t banner_t;                  /* a page turned: said big in the well until then */
    uint32_t val_t;                     /* a knob turned over a picture (SCOPE's, EQ 8's): its name and value shown until then */
    char banner[24];
    int viewdv, viewtrk;                /* SCOPE / SPECTRUM: its VIEW page shown (one more than the device; 0 not) */
    int bus, fxhalf;                    /* FX: the bus shown (0 return A, 1 return B, 2 the master), its knobs 1-4 or 5-8 */
    int btab;                           /* BROWSE: its tab (c_fm1_browse) */
    uint32_t kdead;                     /* keys let go by a view change while held: their release does nothing (the sixth review R5, 407) */
    uint8_t crk;                        /* keys 0-6 whose press put a CHORALROOT type key down: their release lets it go in every view (411) */
    int cr_trk;                         /* .. and the track they went down on: let go there, whatever track is chosen by then (411) */
} F = {.view = FM1_V_TRACK, .oct = 3, .tab = 1, .cr_root = 60};

static const uint8_t WHITE[16] = {0, 2, 4, 6, 7, 9, 11, 12, 14, 16, 18, 19, 21, 23, 24, 26};
static int white_of(int k)              /* the white key a key is, 0..15, or -1 */
{
    for (int i = 0; i < 16; i++)
        if (WHITE[i] == k)
            return i;
    return -1;
}
static int black_of(int k)              /* the black key a key is, 0..10, or -1 */
{
    int n = 0;
    for (int i = 0; i < k; i++)
        n += white_of(i) < 0;
    return white_of(k) < 0 ? n : -1;
}

static const char *const VNAME[FM1_NV] = {"TRACK", "KEYS", "STEPS", "SESSION", "MIX", "BROWSE", "TRANSPORT", "FX"};
int fm1_view(void) { return F.view; }
const char *fm1_view_name(int v) { return v >= 0 && v < FM1_NV ? VNAME[v] : ""; }

/* ------------------------------------------------------------------ the Move's own controls, fed as the Move sends them */
static void move_note(int n, int vel)
{
    const uint8_t p[4] = {0x09, (uint8_t)(vel ? 0x90 : 0x80), (uint8_t)n, (uint8_t)vel};
    c_midi(p);
}
static void move_cc(int cc, int v)
{
    const uint8_t p[4] = {0x0B, 0xB0, (uint8_t)cc, (uint8_t)v};
    c_midi(p);
}
static void move_turn(int cc, int d)    /* a relative turn: 1..63 one way, 65..127 the other */
{
    while (d) {
        const int k = d > 63 ? 63 : d < -63 ? -63 : d;
        move_cc(cc, k > 0 ? k : 128 + k);
        d -= k;
    }
}
static void move_click(int cc) { move_cc(cc, 127), move_cc(cc, 0); }

/* the Move on a tracks' mixer page: Session Mode, or Note Mode with the mixer up, on TRACK .. SEND B, a track shown. Only a key that needs
 * steps or a device shown (a white key as a step, a black key as a device) leaves it; a knob or an encoder turn, or a view's button, never
 * changes the Move's mode, page, bank or mixer (the fifth read F1, docs/M0-AUDIT.md 370) */
static int tracks_mixer(void)
{
    return fm1_sx() < 0 && ((C.mode == MODE_NOTE && C.mixer) || C.mode == MODE_SESSION) && C.spg >= SP_TRACK && C.spg <= SP_SB;
}
static void note_mode(void)             /* the step keys are steps only in Note Mode: there, as a quick click on Note/Session puts it */
{
    /* never when the click would change whose view it is (Y1, 340): on a return's mixer page, in Session Mode or from FX, its
     * steps and knobs are already its own, and the Move stays where it is; Session Mode among the returns (their clips' columns)
     * goes to Note Mode still among them; a track's page as before */
    if (tracks_mixer())
        c_fm1_note_mode(0);                              /* a tracks' mixer page: the click there flips the bank (and in Note Mode the mixer's
                                                         * steps are S1, S2): the chosen track's Note Mode, with no click (Y6, 349) */
    else if (C.mode != MODE_NOTE && fm1_lo() == (C.sview ? FD_NT + C.strk : C.trk) && (fm1_sx() < 0 || c_ssview()))
        c_fm1_note_mode(1);                             /* (set, never a simulated click: with Shift held or latched that is Shift + Note, F8, 377) */
}

/* TRACK among the returns (Y2, docs/M0-AUDIT.md 341): the return's or the master's own chain, as a track's: its effects, then its
 * modulators, as the black keys, ten at a time with the chosen among them; the box the Move marks (C.sxsel) the chosen one; its
 * names, its pages and its words the return's, never the hidden track's */
static int sx_keys(int s, int out[10])
{
    int all[FD_NINS + FD_NMOD], n = 0, at = 0, k = 0;
    const int ne = m_sx_n(&P, s), nm = mm_mod_n(&P.sxm[s]);
    for (int i = 0; i < ne; i++)
        all[n++] = i + 1;
    for (int i = 0; i < nm; i++)
        all[n++] = SXB_MOD0 + i;
    for (int i = 0; i < n; i++)
        if (all[i] == C.sxsel[s])
            at = i;
    for (int i = at - 9 < 0 ? 0 : at - 9; i < n && k < 10; i++)
        out[k++] = all[i];
    return k;
}
static const fd_dev *sx_box_dev(int s, int box)       /* its device: an effect's, a modulator's, its SEQ's, its MACROS', its MIX's; none for a + */
{
    return box == 0 ? dev_of(C.trk, DV_SMIX0 + s) : sxb_ok(s, box) ? sxb_dev(s, box) : 0;
}
static int sx_box_off(int s, int box)
{
    const int ms = sxb_mod(s, box);
    return ms >= 0 ? P.sxm[s].modoff >> ms & 1 : box >= 1 && box <= m_sx_n(&P, s) ? m_sx_off(&P, s, box - 1) : 0;
}
static int sx_pg_at(int s)                              /* the chosen box's page shown; -1: it has none */
{
    const int box = C.sxsel[s];
    const fd_dev *d = sx_box_dev(s, box);
    if (!d || !d->npage || !sxb_ok(s, box))
        return -1;
    return *sxb_pg(s, box) < d->npage ? *sxb_pg(s, box) : 0;
}
static const fd_page *sx_page(int s) { const int p = sx_pg_at(s); return p < 0 ? 0 : &sx_box_dev(s, C.sxsel[s])->page[p]; }
static int sx_halves(void) { fd_target g; return c_target(4, &g) ? 2 : 1; }   /* the knobs the Move gives it now: 1-4, and 5-8 where it has them */
static int sx_pages(int s, int *at)                     /* the FM-1's pages of four of the chosen box, and which is shown */
{
    const int cur = sx_pg_at(s);
    const fd_dev *d = sx_box_dev(s, C.sxsel[s]);
    int n = 0;
    *at = F.half;
    if (cur < 0)
        return sx_halves();
    for (int p = 0; p < d->npage; p++) {
        if (p == cur)
            *at = n + F.half;
        n += d->page[p].n > 4 ? 2 : 1;
    }
    return n;
}
static const fd_page *view_page(void) { int n = 0; return fm1_sx() >= 0 ? sx_page(fm1_sx()) : c_page(&n); }     /* the page the knobs are on: the view's */

/* ------------------------------------------------------------------ the views' words */
static void fm1_say_view(void)
{
    const int t = C.trk;
    switch (F.view) {
    case FM1_V_TRACK: {
        const int sx = fm1_sx();                        /* (among the returns: the return's, its chosen box, Y2) */
        const fd_dev *d = sx >= 0 ? sx_box_dev(sx, C.sxsel[sx]) : c_dev(t);
        const fd_page *pg = view_page();
        if (sx >= 0)
            say("FM-1, %s, %s%s%s, knobs %d to %d", lo_say(fm1_lo()), d ? d->say : "", pg ? ", " : "", pg ? pg->name : "",
                F.half * 4 + 1, F.half * 4 + 4);
        else
            say("FM-1, track %d, %s%s%s, knobs %d to %d", t + 1, d ? d->say : "", pg ? ", " : "", pg ? pg->name : "",
                F.half * 4 + 1, F.half * 4 + 4);
        break;
    }
    case FM1_V_KEYS: say("FM-1, keys, track %d, octave %d", t + 1, F.oct); break;
    case FM1_V_STEPS: {
        const int lo = fm1_lo();                          /* (the lane owner's: a return's or the master's among the returns, U5, 328) */
        if (lo >= FD_NT)
            say("FM-1, steps, %s, clip %d, steps %d to %d", lo_say(lo), c_lo_sel(lo) + 1, C.spage[lo] * 16 + 1, C.spage[lo] * 16 + 16);
        else
            say("FM-1, steps, track %d, clip %d, steps %d to %d", t + 1, P.t[t].clip_sel + 1, C.spage[t] * 16 + 1, C.spage[t] * 16 + 16);
        break;
    }
    case FM1_V_SESSION: say("FM-1, session, scenes %d to %d", F.scene_top + 1, F.scene_top + 4); break;
    case FM1_V_MIX: say("FM-1, mix, track %d", t + 1); break;
    case FM1_V_FX: say("FM-1, FX, %s", F.bus == 2 ? "master" : F.bus ? "return B" : "return A"); break;
    case FM1_V_BROWSE: say("FM-1, %s", C.ov ? c_ov_title() : "browse: nothing open"); break;
    default: say("FM-1, transport, %s, %.1f beats a minute", Q.playing ? "playing" : "stopped", (double)P.bpm); break;
    }
}
static void bus_show(void)              /* FX: the Move's mixer, on the bus shown (its returns' and master's pages) */
{
    C.mixer = 1, C.tset = 0, C.spg = SP_RA + F.bus;
}
static void steps_let_go(void)          /* every step a white key pressed on the Move, let go there (F3, 372) */
{
    for (int w = 0; w < 16; w++)
        if (F.wstep >> w & 1)
            move_note(N_STEP0 + w, 0);
    F.wstep = 0;
}
/* a view change lets go of what the FM-1 holds (the sixth review R5, docs/M0-AUDIT.md 407): a device's key (what K4, ALGORITHM, PRESETS
 * and SELECT do while it is held, and what its release would do), a track key held in SESSION, any key held whose press played no note and
 * pressed no Move step; each one's later release does nothing. A note (Y4, 340) and a Move step (F3, 372) end at their own release, as before */
static void held_let_go(void)
{
    for (int k = 0; k < 27; k++) {
        const int w = white_of(k);
        if (F.key[k] && F.key_pitch[k] < 0 && !(w >= 0 && (F.wstep >> w & 1)) && !(k < 7 && (F.crk >> k & 1)))     /* (a chord type key: its own
                                                         * release lets it go, 411) */
            F.kdead |= 1u << k;
    }
    F.dkey = 0, F.dlist = 0, F.dagain = 0, F.dused = 0, F.held_trk = 0;
}
static void fx_leave(void)               /* out of FX: the Move as it was when FX was entered, whose view it was with it (F6, 375); the snapshot forgotten */
{
    if (F.fxw.on)
        C.mode = F.fxw.mode, C.spg = F.fxw.spg, C.mixer = F.fxw.mixer, C.tset = F.fxw.tset, C.sview = F.fxw.sview, C.mixbank = F.fxw.bank,
        C.mix_from = F.fxw.from, F.fxw.on = 0;
    else                                                /* (not reached: FX is entered only by go(), which takes the snapshot; kept as a guard, and the
                                                         * mixer shut here forgets where it was opened from, as 381's rule: 405) */
        C.mixer = 0, C.spg = SP_LEVEL, C.mix_from = 0;
}
static void go_to(int v, int speak)    /* speak 0: the view not said here, a caller says it once when it has chosen what it shows (414) */
{
    if (v != F.view) {
        held_let_go();
        if (F.view == FM1_V_FX)
            fx_leave();
        if (v == FM1_V_FX)
            F.fxw.on = 1, F.fxw.mode = C.mode, F.fxw.spg = C.spg, F.fxw.mixer = C.mixer, F.fxw.tset = C.tset, F.fxw.sview = C.sview, F.fxw.bank = C.mixbank,
            F.fxw.from = C.mix_from;
        F.view = v;
        if (v == FM1_V_FX)
            bus_show(), F.fxhalf = 0;
        if (v == FM1_V_BROWSE && !C.ov) {               /* BROWSE: its tab's list. A step a white key holds is let go once the list is open (the Move marks it
                                                         * let go with no click: F3, 372; 412); a tab refused opens none and lets none go */
            c_fm1_browse(F.btab, fm1_sx());
            if (C.ov)
                steps_let_go();
        }
        if ((v == FM1_V_TRACK || v == FM1_V_STEPS || v == FM1_V_KEYS) && !tracks_mixer())
            note_mode();                                /* (a view's button never leaves a tracks' mixer page: F1, 370) */
    }
    if (speak)
        fm1_say_view();
}
static void go(int v) { go_to(v, 1); }

/* ------------------------------------------------------------------ what the FM-1's knobs are */
static int track_knob(int k, fd_target *g) { return c_target(F.half * 4 + k, g); }
static int clicks(const fd_param *p, int d)    /* the Move's clicks for one FM-1 detent: its knob moves a choice one step in 6, a small whole number in 4 */
{
    if (!p || p->kind == K_CONT)
        return d;
    if (p->kind == K_INT)
        return p->max - p->min > 16 ? d : d * 4;
    return d * 6;
}
static int half_count(void)             /* the FM-1's pages of four in the Move's page shown: its knobs 1-4, and 5-8 where it has them */
{
    if (fm1_sx() >= 0)
        return sx_halves();
    int n = 0;
    const fd_page *pg = c_page(&n);
    return pg && pg->n > 4 ? 2 : 1;
}
/* the FM-1's pages of the chosen device: how many, and which is shown (round 2: dots first in the panel's top line) */
static int has_view(int t, int dv)       /* SCOPE and SPECTRUM: a page of their own, the picture over the whole screen; their first (the owner, 13 December) */
{
    const int sl = DV_INS_SLOT(dv);
    return sl >= 0 && (P.t[t].ins[sl] == IN_SCOPE || P.t[t].ins[sl] == IN_SPECTRUM);
}
static int on_view(void) { return fm1_sx() < 0 && F.viewdv && F.viewdv == C.dev[C.trk] + 1 && F.viewtrk == C.trk && has_view(C.trk, C.dev[C.trk]); }
static void view_set(int on)
{
    const int t = C.trk, dv = C.dev[t];
    F.viewdv = on ? dv + 1 : 0, F.viewtrk = t;
    if (on && dv >= 0 && dv < DV_NBELT)                 /* its knobs are the first page's */
        C.page[t][dv] = 0, F.half = 0;
}
static int fm1_pages(int *at)
{
    if (fm1_sx() >= 0)                                  /* (among the returns: the chosen box's, Y2) */
        return sx_pages(fm1_sx(), at);
    const int t = C.trk, dv = C.dev[t];
    const fd_dev *dev = c_dev(t);
    const int view = has_view(t, dv);
    if (!dev || !dev->npage || dv < 0 || dv >= DV_NBELT) {
        *at = F.half;
        return half_count();
    }
    const int cur = C.page[t][dv] < 0 ? 0 : C.page[t][dv];
    int n = 0;
    *at = 0;
    if (c_nb_page(dev, cur))                            /* (the Move went on to BEND, which has no second four) */
        F.half = 0;
    for (int p = 0; p < dev->npage; p++) {
        if (p == cur)
            *at = n + F.half;
        if (!c_nb_page(dev, p))                         /* (BEND is the Move's alone: 809) */
            n += dev->page[p].n > 4 ? 2 : 1;
    }
    *at = view && on_view() ? 0 : *at + view;           /* the VIEW first, then the pages with knobs */
    return n + view;
}
static void page_banner(void)           /* a page turned: said big in the well for a second, and aloud */
{
    int at;
    const int np = fm1_pages(&at);
    const fd_page *pg = view_page();
    const char *nm = on_view() ? "VIEW" : pg ? pg->name : "";
    snprintf(F.banner, sizeof F.banner, "PAGE %d  %s", at + 1, nm);
    F.banner_t = F.now + 1500;
    say("Page %d of %d, %s", at + 1, np, on_view() ? "the view" : nm);
}
static void algo_turn(int d)            /* ALGORITHM: the FM-1's pages of four (decision 6: halves of the Move's pages) */
{
    const int t = C.trk, dv = C.dev[t];
    const fd_dev *dev = c_dev(t);
    int before, after;
    fm1_pages(&before);
    while (d) {
        const int step = d > 0 ? 1 : -1;
        int h = F.half + step;
        if (on_view()) {                                /* the VIEW page, the first: on from it to the first page with knobs */
            if (step < 0)
                break;
            view_set(0);
            if (dv >= 0 && dv < DV_NBELT)
                C.page[t][dv] = 0, C.indev[t] = 1;
            F.half = 0;
        } else if (h >= 0 && h < half_count())
            F.half = h;
        else if (dev && dev->npage > 1 && dv >= 0 && dv < DV_NBELT) {
            const int pg = C.page[t][dv] < 0 ? 0 : C.page[t][dv], to = pg + (c_nb_page(dev, pg + step) ? 2 * step : step);     /* (over BEND, the Move's alone: 809) */
            if (to < 0 && has_view(t, dv))              /* before the first page: the VIEW */
                view_set(1);
            else if (to < 0 || to >= dev->npage)
                break;
            else {
                C.page[t][dv] = to, C.indev[t] = 1;
                F.half = step > 0 ? 0 : half_count() - 1;
            }
        } else if (step < 0 && has_view(t, dv))
            view_set(1);                                /* a device of one page: its VIEW before it */
        else
            break;
        d -= step;
    }
    F.last_knob = 0;
    fm1_pages(&after);
    if (after != before)
        page_banner();
}
static void sx_page_next(int s);
static void page_next(void)             /* the chosen device's black key again: its next page, round to the first (Fizz's group keys) */
{
    if (fm1_sx() >= 0) {
        sx_page_next(fm1_sx());
        return;
    }
    const int t = C.trk, dv = C.dev[t];
    int at;
    const int n = fm1_pages(&at);
    if (n < 2)
        return;
    if (at + 1 < n)
        algo_turn(1);
    else {                                              /* round to the first: the VIEW where there is one */
        view_set(has_view(t, dv));
        if (dv >= 0 && dv < DV_NBELT)
            C.page[t][dv] = 0;
        F.half = 0;
        page_banner();
    }
}

/* SELECT among the returns (Y2, 341): the chosen box's pages, then on into the box before or after, as a track's; the Move's own marks
 * (C.sxsel, C.sxin 2: in its pages, C.sxpg), so its screen and its knobs follow */
static void sx_walk(int s, int d)
{
    int before, after;
    const int box0 = C.sxsel[s];
    sx_pages(s, &before);                               /* (an encoder's turn: the Move's mode left as it is, F1, 370) */
    while (d) {
        const int step = d > 0 ? 1 : -1, box = C.sxsel[s], h = F.half + step, cur = sx_pg_at(s);
        const fd_dev *dv = sx_box_dev(s, box);
        if (h >= 0 && h < sx_halves())
            F.half = h;
        else if (cur >= 0 && cur + step >= 0 && cur + step < dv->npage) {
            *sxb_pg(s, box) = (uint8_t)(cur + step), C.sxin[s] = 2;
            F.half = step > 0 ? 0 : sx_halves() - 1;
        } else {
            int dk[10], i;
            const int n = sx_keys(s, dk);
            for (i = 0; i < n && dk[i] != box; i++)
                ;
            const int to = i + step;
            if (i >= n || to < 0 || to >= n)
                break;
            const fd_dev *nd = sx_box_dev(s, dk[to]);
            C.sxsel[s] = (uint8_t)dk[to], C.sxin[s] = 2;
            if (nd && nd->npage)
                *sxb_pg(s, dk[to]) = (uint8_t)(step > 0 ? 0 : nd->npage - 1);
            F.half = step > 0 ? 0 : sx_halves() - 1;
        }
        d -= step;
    }
    F.last_knob = 0;
    sx_pages(s, &after);
    if (after != before || C.sxsel[s] != box0)
        page_banner();
}
static void sx_page_next(int s)         /* the chosen box's key again: its next page, round to the first */
{
    int at;
    const int n = sx_pages(s, &at);
    if (n < 2)
        return;
    if (at + 1 < n)
        sx_walk(s, 1);
    else {
        if (sx_pg_at(s) >= 0)
            *sxb_pg(s, C.sxsel[s]) = 0;
        C.sxin[s] = 2, F.half = 0;
        page_banner();
    }
}

static void page_walk(int d)            /* SELECT: the pages of the chosen device; past its first or last, the device before or after */
{
    if (fm1_sx() >= 0) {                                /* (among the returns: the return's chain, Y2) */
        sx_walk(fm1_sx(), d);
        return;
    }
    if (tracks_mixer()) {                               /* a tracks' mixer page: its two halves, then on into the next mixer page by the Move's wheel, as it walks
                                                         * on into the next device elsewhere; never the mixer shut, the mode or the bank (the design session, F1, 370) */
        while (d) {
            const int step = d > 0 ? 1 : -1, h = F.half + step;
            if (h >= 0 && h < half_count())
                algo_turn(step);
            else if ((step < 0 && C.spg <= SP_TRACK) || (step > 0 && C.spg >= SP_SB))
                break;                                  /* (the first half of the first tracks' mixer page, or the last half of the last: no further,
                                                         * never the clips' page or RETURN A's, from which SELECT is not the mixer's to walk back:
                                                         * the sixth review R9, docs/M0-AUDIT.md 404; its other end, 414) */
            else {
                move_turn(CC_JOG, step);
                F.half = step > 0 ? 0 : half_count() - 1;
            }
            d -= step;
        }
        return;
    }
    const int t = C.trk;
    while (d) {
        const int step = d > 0 ? 1 : -1;
        int at;
        const int n = fm1_pages(&at);
        if ((step > 0 && at + 1 < n) || (step < 0 && at > 0)) {
            algo_turn(step);
            C.indev[t] = 1;
        } else {
            int ch[NCHAIN], all[NCHAIN], na = 0, i;
            const int nc = c_chain(t, ch);
            for (i = 0; i < nc; i++)
                if (ch[i] != DV_MACS && ch[i] != DV_SEQ && ch[i] != DV_MIX && ch[i] != DV_ADD && ch[i] != DV_MADD && ch[i] != DV_MODADD)
                    all[na++] = ch[i];
            for (i = 0; i < na && all[i] != C.dev[t]; i++)
                ;
            const int to = i + step;
            if (i >= na || to < 0 || to >= na)
                break;
            const int dv = all[to];
            const fd_dev *dev = dev_of(t, dv);
            C.dev[t] = dv, C.indev[t] = 1;
            if (dv < DV_NBELT)
                C.page[t][dv] = step > 0 || !dev || !dev->npage ? 0 : dev->npage - 1;
            F.half = step > 0 ? 0 : half_count() - 1;
            view_set(step > 0 && has_view(t, dv));      /* on into a SCOPE: its first page, the VIEW */
            page_banner();
        }
        d -= step;
    }
}

/* the black keys are the devices (round 2): the chain in order without the sequencer, the mixer and the + boxes; ten
 * at a time, scrolled so the chosen one is among them */
static int dev_keys(int t, int out[10], int *first_out)
{
    int ch[NCHAIN], all[NCHAIN], n = 0, at = 0;
    const int nc = c_chain(t, ch);
    for (int i = 0; i < nc; i++) {
        const int dv = ch[i];
        if (dv == DV_MACS || dv == DV_SEQ || dv == DV_MIX || dv == DV_ADD || dv == DV_MADD || dv == DV_MODADD)
            continue;
        if (dv == C.dev[t])
            at = n;
        all[n++] = dv;
    }
    int first = at - 9 < 0 ? 0 : at - 9;
    if (first_out)
        *first_out = first;
    int k = 0;
    for (int i = first; i < n && k < 10; i++)
        out[k++] = all[i];
    return k;
}
static uint16_t dev_hue(int dv)         /* its kind's colour: MIDI effect yellow, instrument orange, audio effect cyan, modulator violet */
{
    return DV_MFX_SLOT(dv) >= 0 ? YELLOW : DV_MOD_SLOT(dv) >= 0 ? RGB(0x9b7bff) : DV_INS_SLOT(dv) >= 0 ? CYAN : ORANGE;
}

/* the layouts (round 2): what this track can have */
static int croot_slot(int t)
{
    for (int sl = 0; sl < FD_NMFX; sl++)
        if (P.t[t].mfx[sl] == MZ_CROOT)
            return sl;
    return -1;
}
static int lay_ok(int t, int l)
{
    return l == LAY_NONE || l == LAY_CHROM || (l == LAY_DRUM && P.t[t].type == TY_KIT) || (l == LAY_CROOT && croot_slot(t) >= 0);
}
static int lay_active(void)             /* the chosen track's layout, when it is on and still possible; LAY_NONE else */
{
    const int t = C.trk, l = F.layout[t];
    return F.lay_on[t] && l != LAY_NONE && lay_ok(t, l) && (F.view == FM1_V_TRACK || F.view == FM1_V_STEPS || F.view == FM1_V_TRANSPORT) ? l : LAY_NONE;
}
static int held_long(uint32_t t0, int down) { return down && F.now - t0 >= FD_HOLD_MS; }
static int b11_down(void) { return F.key[25]; }

static void value_say(const fd_target *g)
{
    char num[16], unit[8], sp[64];
    par_text(g->p, c_target_get(g), num, unit, sp);
    say("%s: %s", g->p->name, sp);
}

static void mix_turn(int k, int d)
{
    static const int ID[4] = {MX_LEVEL, MX_PAN, MX_S1, MX_S2};
    const int t = C.trk, id = ID[k];
    const fd_dev *dev = dev_of(t, DV_MIX);
    const float was = dev_get(t, DV_MIX, id), v = fmaxf(0, fminf(1, was + (float)d * 0.01f));
    c_fm1_param(t, DV_MIX, id, v);
    fd_target g = {t, DV_MIX, dev, &dev->par[id], 0};
    value_say(&g);
}

/* STEPS (the owner, 13 December 2026): the knobs' names always shown; SELECT turns banks of four; the lanes drawn are
 * those of the last knob turned. A step held: its own values. None held: the track's own for new steps, where it has
 * one (the SEQ device's TRIG values, as the Move's chain edits them) */
enum { SL_NOTE, SL_VEL, SL_LEN, SL_MICRO, SL_CHANCE, SL_COND, SL_RATCH, SL_SLIDE, SL_FUNC, SL_AMOUNT, SL_N,
       SL_LLEN = SL_N, SL_LSPEED, SL_LDIR, SL_SEQ,      /* (past SL_N: a kit's lane, not a step's: no bars) */
       SL_C2, SL_C3, SL_C4, SL_ALL };                   /* the chord's notes over its lowest (NOTES) */
/* the banks (the owner, 13 December 2026): four on each track. NOTES (the step's chord: its lowest note, then three
 * more above it, each turned down to nothing to take it out) and STEP on a melodic track; STEP, TRIG, FUNC and LANE on
 * a kit, whose notes are its pads */
#define NBANK_ALL 5
enum { BK_NOTES, BK_STEP, BK_TRIG, BK_FUNC, BK_LANE };
static const char *const BANK_ALL_NAME[NBANK_ALL] = {"NOTES", "STEP", "TRIG", "FUNC", "LANE"};
static const int8_t BANK_ALL[NBANK_ALL][4] = {{SL_NOTE, SL_C2, SL_C3, SL_C4}, {SL_VEL, SL_LEN, SL_MICRO, -1},
                                              {SL_CHANCE, SL_COND, SL_RATCH, SL_SLIDE}, {SL_FUNC, SL_AMOUNT, -1, -1},
                                              {SL_LLEN, SL_LSPEED, SL_LDIR, SL_SEQ}};
static int bank_id(int i)                               /* the i-th bank this track shows */
{
    static const int8_t MEL[4] = {BK_NOTES, BK_STEP, BK_TRIG, BK_FUNC}, KIT[4] = {BK_STEP, BK_TRIG, BK_FUNC, BK_LANE};
    return (lo_kit(fm1_lo()) ? KIT : MEL)[i & 3];          /* (a return's: as a synth's, 328) */
}
#define NBANK 4
#define BANK_NAME_OF(i) BANK_ALL_NAME[bank_id(i)]
#define BANK_OF(i) BANK_ALL[bank_id(i)]
static const char *const SL_LANE_LAB[4] = {"LEN", "RATE", "DIR", "SEQ"};
static const char *const SL_LANE_SAY[4] = {"Lane length", "Lane rate", "Lane direction", "Sequencer"};
static int nbank(void) { return NBANK; }
static void lane_text(int l, char *out, int cap)       /* the chosen pad's lane: its value, or the clip's ("CLIP") */
{
    const int t = fm1_lo(), pad = t < FD_NT ? P.t[t].pad_sel & (FD_NLANE - 1) : 0;
    const fd_lane *q = &c_clip()->lane[pad];
    if (l == SL_LLEN)
        q->len ? snprintf(out, (size_t)cap, "%d", q->len) : snprintf(out, (size_t)cap, "CLIP");
    else if (l == SL_LSPEED)
        snprintf(out, (size_t)cap, "%s", q->speed ? FD_SPEED_NAME[(q->speed - 1) % FD_NSPEED] : "CLIP");
    else if (l == SL_LDIR)
        snprintf(out, (size_t)cap, "%s", q->dir ? FD_DIR_NAME[(q->dir - 1) % DIR_N] : "CLIP");
    else
        snprintf(out, (size_t)cap, "%s", t < FD_NT && P.t[t].seq == SQ_LANES ? "LANES" : "STEP");
}
static void lane_turn(int l, int d)
{
    const int t = fm1_lo(), cl = c_lo_sel(t);
    if (t >= FD_NT)                                     /* (a kit's lanes: no bank of a return's, 328) */
        return;
    const int pad = P.t[t].pad_sel & (FD_NLANE - 1);
    const fd_lane *q = &c_clip()->lane[pad];
    const int dd = d > 0 ? 1 : -1;
    char b[16];
    if (l == SL_SEQ) {
        c_fm1_cmd(FC_SEQ_TYPE, t, -1, dd > 0 ? SQ_LANES : SQ_STEP, 0, 0, 0);
    } else if (l == SL_LLEN) {
        const int v = q->len + dd;
        c_fm1_cmd(FC_LANE_SET, t, cl, pad, 0, v < 0 ? 0 : v > FD_LANE_MAX ? FD_LANE_MAX : v, 0);
    } else {
        const int n = l == SL_LSPEED ? FD_NSPEED : DIR_N, cur = (l == SL_LSPEED ? q->speed : q->dir) - 1, v = cur + dd;
        c_fm1_cmd(FC_LANE_SET, t, cl, pad, l == SL_LSPEED ? 1 : 2, v < -1 ? -1 : v >= n ? n - 1 : v, 0);
    }
    lane_text(l, b, sizeof b);
    say("%s: %s%s", SL_LANE_SAY[l - SL_LLEN], strcmp(b, "CLIP") ? b : "the clip's",
        l != SL_SEQ && P.t[t].seq != SQ_LANES ? ". It plays under the LANES sequencer" : "");
}
static const char *const SL_LAB[SL_N] = {"NOTE", "VEL", "LENGTH", "MICRO", "CHANCE", "COND", "RATCH", "SLIDE", "FUNC", "AMOUNT"};
static const char *const SL_SAY[SL_N] = {"Note", "Velocity", "Length", "Micro timing", "Chance", "Condition", "Ratchet", "Slide", "Function", "Amount"};
static const int8_t SL_TG[SL_N] = {-1, -1, TG_LENGTH, TG_MICRO, TG_CHANCE, TG_COND, TG_RATCH, TG_SLIDE, TG_FUNC, TG_AMOUNT};
static const int8_t SL_TRIG[SL_N] = {-1, -1, -1, -1, 0, 1, 2, 5, 3, 4};       /* TRIG_SET's b */
static int s_bank, s_lane = SL_VEL;

static const fd_param *ln_par(int l)
{
    const fd_dev *sd = dev_of(C.trk, DV_SEQ);
    return SL_TG[l] >= 0 && sd ? dev_param(sd, SL_TG[l]) : 0;
}
static const fd_note *note_at(const fd_clip *c, int s)
{
    for (int i = 0; i < c->nn; i++)
        if (c->n[i].step == s)
            return &c->n[i];
    return 0;
}
enum { SK_NONE, SK_TRIG, SK_LOCKED, SK_GHOST };
static int step_kind(int t, const fd_clip *c, int s);
static void dither(int x, int y, int w, int h, uint16_t c);
static int held_step(int *s)
{
    int hs[16];
    const int n = c_held_steps(hs);
    if (n)
        *s = hs[0];
    return n;
}
static void step_fill(int s)            /* a step held with no note: one put on it first (the owner: a knob turned on an empty step adds it) */
{
    const int t = fm1_lo();
    const fd_clip *c = c_clip();
    int idx[FD_CHORD];
    if (m_step_notes(c, s, idx) && (!lo_kit(t) || c_step_on(t, c, s)))
        return;
    if (t >= FD_NT) {                                   /* a return's step: on, at the one pitch its clip keeps, as the Move's step press puts it (256) */
        c_fm1_cmd(FC_NOTE_PUT, t, c_lo_sel(t), s, 60, 100, 0);
        return;
    }
    const fd_trig *g = &c->t[s];
    const int pitch = P.t[t].type == TY_KIT ? 36 + (P.t[t].pad_sel & (FD_NPAD - 1)) : 12 * (F.oct + 2) + m_t_root(&P.t[t]);
    const int vel = g->gvel ? g->gvel : 100, len = g->glen ? g->glen : P.t[t].deflen ? P.t[t].deflen : FD_SUB;
    c_fm1_cmd(FC_NOTE_PUT, t, c_lo_sel(t), s, pitch, vel, (float)len);
}
static int chord_of(const fd_clip *c, int s, int p[FD_CHORD], int *vel, int *len)
{
    int idx[FD_CHORD];
    const int n = m_step_notes(c, s, idx);
    for (int i = 0; i < n; i++)
        p[i] = c->n[idx[i]].pitch;
    for (int i = 1; i < n; i++)                         /* lowest first */
        for (int j = i; j > 0 && p[j] < p[j - 1]; j--) {
            const int x = p[j];
            p[j] = p[j - 1], p[j - 1] = x;
        }
    for (int i = 0; i < n; i++)
        if (c->n[idx[i]].pitch == p[0] && vel)
            *vel = c->n[idx[i]].vel, *len = c->n[idx[i]].len;
    return n;
}
static void chord_text(int j, const fd_clip *c, int s, char *out, int cap)     /* NOTES' knob j (1..3): how far over the lowest */
{
    static const char *const NN[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    int p[FD_CHORD];
    const int n = s >= 0 ? chord_of(c, s, p, 0, 0) : 0;
    if (j < n)
        snprintf(out, (size_t)cap, "+%d %s", p[j] - p[0], NN[p[j] % 12]);
    else
        snprintf(out, (size_t)cap, "-");
}
static void chord_turn(int j, int d)                    /* NOTES: j 0 the lowest, the chord moving with it; 1..3 a note over it */
{
    const int t = fm1_lo(), cl = c_lo_sel(t);
    int s, p[FD_CHORD], vel = 100, len = FD_SUB;
    if (t >= FD_NT) {                                   /* (a return's step has no notes to move: 328) */
        lo_no(SL_NOTE);
        return;
    }
    static const char *const NN[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    if (!held_step(&s)) {
        say(j ? "Note %d: hold a step" : "Lowest note: hold a step", j + 1);
        return;
    }
    step_fill(s);
    const int n = chord_of(c_clip(), s, p, &vel, &len);
    if (!n)
        return;
    if (j == 0) {                                       /* the whole chord up or down */
        if (p[0] + d < 0 || p[n - 1] + d > 127)
            return;
        for (int i = d > 0 ? n - 1 : 0; (d > 0 ? i >= 0 : i < n) && !c_fm1_hush(); i += d > 0 ? -1 : 1)     /* (stopped at a REC_BUSY refusal: 477) */
            c_fm1_cmd(FC_NOTE_EDIT, t, cl, s, p[i], 2, (float)(p[i] + d));
        say("Lowest note: %s%d", NN[(p[0] + d) % 12], (p[0] + d) / 12 - 2);
        return;
    }
    if (j > n)                                          /* (a knob past the notes there are: the next one to add) */
        j = n;
    const int cur = j < n ? p[j] - p[0] : 0, lo = j > 1 ? p[j - 1] - p[0] + 1 : 1, hi = j + 1 < n ? p[j + 1] - p[0] - 1 : 36;
    int to = cur ? cur + d : (d > 0 ? lo + d - 1 : 0);
    if (cur && to < lo) {                               /* turned down past the note below: taken out, the chord collapses */
        c_fm1_cmd(FC_NOTE_DEL, t, cl, s, p[j], 0, 0);
        say("Note %d out", j + 1);
        return;
    }
    if (!cur && to <= 0)
        return;
    to = to > hi ? hi : to;
    if (to < lo || p[0] + to > 127)
        return;
    if (cur)
        c_fm1_cmd(FC_NOTE_EDIT, t, cl, s, p[j], 2, (float)(p[0] + to));
    else
        c_fm1_cmd(FC_NOTE_PUT, t, cl, s, p[0] + to, vel, (float)len);
    say("Note %d: %s%d, plus %d", j + 1, NN[(p[0] + to) % 12], (p[0] + to) / 12 - 2, to);
}

/* a lane's value on step s (s < 0: the track's own for new steps). 0: none there */
static int ln_raw(int l, const fd_clip *c, int s, float *v)
{
    const int t = fm1_lo();
    static const fd_trig none;                          /* (a return has no values of its own for new steps: the Move's "Hold a step", 328) */
    const fd_track *tk = t < FD_NT ? &P.t[t] : 0;
    if (s < 0 && !tk)
        return 0;
    if (l <= SL_MICRO) {
        if (s < 0) {
            if (l != SL_LEN)
                return 0;
            *v = tk->deflen;
            return 1;
        }
        const fd_note *n = note_at(c, s);
        if (!n) {                                       /* a ghost step: its own velocity, length, offset */
            const fd_trig *gt = &c->t[s];
            if (l == SL_NOTE || !(gt->gvel || gt->glen || gt->gmicro))
                return 0;
            *v = l == SL_VEL ? gt->gvel : l == SL_LEN ? gt->glen : gt->gmicro;
            return 1;
        }
        if (l == SL_NOTE) {                             /* the lowest of the step's notes */
            int p[FD_CHORD];
            chord_of(c, s, p, 0, 0);
            *v = p[0];
            return 1;
        }
        *v = l == SL_VEL ? n->vel : l == SL_LEN ? n->len : n->micro;
        return 1;
    }
    const fd_trig *g = s < 0 ? &tk->deftrig : &c->t[s], *d = tk ? &tk->deftrig : &none;
    switch (l) {
    case SL_CHANCE: *v = g->chance ? g->chance : d->chance ? d->chance : 100; break;
    case SL_COND: *v = g->cond; break;
    case SL_RATCH: *v = g->ratch ? g->ratch : d->ratch ? d->ratch : 1; break;
    case SL_SLIDE: *v = (g->flags & TF_SLIDE) != 0; break;
    case SL_FUNC: *v = g->func; break;
    default: *v = g->amt; break;
    }
    return 1;
}
static float ln_norm(int l, float v)
{
    const fd_param *p = ln_par(l);
    if (p)
        return par_norm(p, v);
    return l == SL_NOTE || l == SL_VEL ? v / 127.0f : 0;
}
static void ln_text(int l, float v, char *out, int cap)
{
    static const char *const NN[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    char num[16], unit[8], sp[64];
    const fd_param *p = ln_par(l);
    if (l == SL_NOTE)
        snprintf(out, (size_t)cap, "%s%d", NN[(int)v % 12], (int)v / 12 - 2);
    else if (l == SL_VEL || !p)
        snprintf(out, (size_t)cap, "%d", (int)v);
    else {
        par_text(p, v, num, unit, sp);
        snprintf(out, (size_t)cap, unit[0] && strcmp(unit, "%") ? "%s %s" : unit[0] ? "%s%s" : "%s", num, unit);
    }
}
static void ln_say(int l, float v, int has)
{
    char b[24];
    if (!has) {
        say("%s", SL_SAY[l]);
        return;
    }
    ln_text(l, v, b, sizeof b);
    say("%s: %s", SL_SAY[l], b);
}

static void step_turn(int k, int d)
{
    if (s_bank >= nbank())
        s_bank = 0;
    const int l = BANK_OF(s_bank)[k];
    if (l < 0)
        return;
    if (bank_id(s_bank) == BK_NOTES) {                  /* the chord: the bars show its lowest notes (a refused one leaves the picture as it was: Y5, 342) */
        if (!lo_dark(SL_NOTE))
            s_lane = SL_NOTE;
        chord_turn(k, d);
        return;
    }
    if (l >= SL_N) {
        lane_turn(l, d);
        return;
    }
    const int t = fm1_lo(), cl = c_lo_sel(t);
    if (lo_dark(l)) {                                   /* a return's step: no pitch, no velocity (328) */
        lo_no(l);
        return;
    }
    s_lane = l;
    int s = -1;
    if (held_step(&s))
        step_fill(s);
    if (s < 0 && t >= FD_NT) {                          /* none held on a return: its steps' values want a step, as the Move's knob says (257) */
        say("Hold a step to set its %s", SL_SAY[l]);
        return;
    }
    const fd_clip *c = c_clip();
    float v;
    if (!ln_raw(l, c, s, &v)) {                         /* no note here (or no value of the track's own): the lane shown, named */
        ln_say(l, 0, 0);
        return;
    }
    const fd_param *p = ln_par(l);
    float to = v + (float)d;
    if (p)
        to = fmaxf(p->min, fminf(p->max, to));
    if (l == SL_LEN)
        to = fmaxf(1, v + (float)(d * FD_SUB / 4));
    if (s < 0) {                                        /* none held: the track's own, for new steps */
        c_fm1_param(t, DV_SEQ, SL_TG[l], to);
    } else if (l <= SL_MICRO) {
        const fd_note *n = note_at(c, s);
        static const int8_t NE[4] = {2, 0, 1, 3};       /* NOTE_EDIT's d: pitch, velocity, length, micro */
        if (l == SL_NOTE || l == SL_VEL)
            to = fmaxf(l == SL_VEL ? 1 : 0, fminf(127, to));
        c_fm1_cmd(FC_NOTE_EDIT, t, cl, s, n->pitch, NE[l], to);
    } else
        c_fm1_cmd(FC_TRIG_SET, t, cl, s, SL_TRIG[l], (int)lroundf(l == SL_SLIDE ? (d > 0) : to), 0);
    ln_raw(l, c_clip(), s, &v);
    ln_say(l, v, 1);
}

static int lo_dark(int l) { return fm1_lo() >= FD_NT && (l == SL_NOTE || l == SL_VEL || l >= SL_C2); }
static void lo_no(int l)                                /* the Move's own refusal (edit_steps, ctl.c) */
{
    if (l == SL_VEL)
        c_lo_refuse("NO VELOCITY", "Its steps play no notes to strike");
    else
        c_lo_refuse("NO NOTE", "Its steps play no notes to move");
}

/* ------------------------------------------------------------------ the events */
static void release_all(void)
{
    for (int k = 0; k < 27; k++)
        if (F.key[k]) {
            const int w = white_of(k);
            if (F.key_pitch[k] >= 0)
                c_fm1_cmd(FC_PAD, F.key_trk[k], -1, F.key_pitch[k], 0, 0, 0);
            else if (w >= 0)
                move_note(N_STEP0 + w, 0);
            F.key[k] = 0, F.key_pitch[k] = -1;
        }
    F.wstep = 0, F.kdead = 0;                           /* (each let go above: F3, 372) */
    static const int MOD_CC[FM1_NB] = {[FM1_B_GLO] = CC_SHIFT, [FM1_B_PLAY] = CC_PLAY, [FM1_B_REC] = CC_REC};
    for (int b = 0; b < FM1_NB; b++)
        if (F.btn[b] && MOD_CC[b])
            move_cc(MOD_CC[b], 0);
    if (C.copy.down)
        move_cc(CC_COPY, 0);
    if (C.del.down)
        move_cc(CC_DELETE, 0);
    const int sl = croot_slot(F.cr_trk);                /* CHORALROOT's type keys let go, on the track they went down on (411) */
    for (int i = 0; i < 8; i++)
        if (sl >= 0 && F.cr_sent >> i & 1)
            c_fm1_cr_key(F.cr_trk, sl, i, 0);
    memset(F.btn, 0, sizeof F.btn);
    F.shift_down = F.shift_map = 0, F.held_trk = 0;
    F.copy_sent = F.del_sent = 0, F.dkey = 0, F.dlist = 0, F.cr_phys = F.cr_sent = 0, F.crk = 0, F.del_dv = 0;
}

void fm1_linked(int on)
{
    faces_init();
    if (on == F.linked)
        return;
    if (!on) {
        release_all();
        if (F.view == FM1_V_FX)                         /* the link dropped in FX leaves it as its button would, the snapshot forgotten, and the FM-1
                                                         * back on TRACK with no press of its own (no note_mode): FX's drawing would put its bus back
                                                         * on the Move (the sixth review R4, docs/M0-AUDIT.md 403) */
            fx_leave(), F.view = FM1_V_TRACK;
    }
    F.linked = on;
    memset(F.key_pitch, -1, sizeof F.key_pitch);
    say(on ? "FM-1 connected" : "FM-1 lost");
    if (on)
        fm1_say_view();
}

static int scale_root(void) { return P.root; }

static void pad_on(int k, int p, int vel)               /* a key that plays: the note on the chosen track, through its MIDI effects */
{
    if (p < 0 || p > 127)
        return;
    F.key_pitch[k] = (int8_t)p, F.key_trk[k] = (int8_t)C.trk;
    c_fm1_cmd(FC_PAD, C.trk, -1, p, F.vel_fixed ? 100 : vel ? vel : 100, 0, 0);
}
static void pad_off(int k)
{
    if (F.key_pitch[k] >= 0)
        c_fm1_cmd(FC_PAD, F.key_trk[k], -1, F.key_pitch[k], 0, 0, 0);     /* (on the track it began on, Y4) */
    F.key_pitch[k] = -1;
}
static const uint8_t BLACK_K[11] = {1, 3, 5, 8, 10, 13, 15, 17, 20, 22, 25};
static int key_pitch_chrom(int k) { return 53 + k + (F.oct - 3) * 12; }     /* F3 at octave 3, as KEYS */
static int key_pitch_scale(int w)                        /* the in-scale keyboard: W1 the root at the octave, then the scale up */
{
    return 12 * (F.oct + 2) + m_t_scale_pitch(&P.t[C.trk], w);
}

/* CHORALROOT's layout (the owner's ChoralRoot FM-1): F#3 G#3 A#3 held are DIM MIN MAJ, G#3 and A#3 together SUS;
 * F3 G3 A3 B3 the extensions 6, m7, M7, 9; C4 up the roots */
static void cr_sync(void)
{
    const int t = F.cr_trk, sl = croot_slot(t);         /* (the track the type keys went down on, 411) */
    if (sl < 0) {                                       /* the device gone: nothing is down in it (the second reader of 411, 442) */
        F.cr_sent = 0;
        return;
    }
    uint8_t want = F.cr_phys & 0xF0;
    const uint8_t ty = F.cr_phys & 7;
    want |= (ty & 6) == 6 ? 8 : ty;                     /* MIN and MAJ together: SUS */
    for (int i = 0; i < 8; i++) {
        const int w = want >> i & 1, s = F.cr_sent >> i & 1;
        if (w != s)
            c_fm1_cr_key(t, sl, i, w);
    }
    F.cr_sent = want;
}
static const int8_t CR_BIT[7] = {4, 0, 5, 1, 6, 2, 7};    /* F3 F#3 G3 G#3 A3 A#3 B3: CHORALROOT's type and extension keys */
static void cr_type_up(int k)                           /* a type key let go: whatever is shown, by its own release (411) */
{
    F.crk &= (uint8_t)~(1u << k);
    F.cr_phys &= (uint8_t)~(1u << CR_BIT[k]);
    cr_sync();
}
static void layout_key(int l, int k, int down, int vel)
{
    const int w = white_of(k), b = black_of(k);
    if (!down) {
        if (l == LAY_CROOT && k < 7) {
            cr_type_up(k);
            return;
        }
        pad_off(k);
        return;
    }
    switch (l) {
    case LAY_CHROM: pad_on(k, key_pitch_chrom(k), vel); break;
    case LAY_DRUM:                                      /* the sixteen white keys: the kit's pads of the bank shown */
        if (w >= 0)
            pad_on(k, 36 + (P.t[C.trk].pad_sel & 16) + w, vel);
        break;
    default:                                            /* LAY_CROOT */
        if (k < 7) {
            if (F.cr_trk != C.trk && (F.crk || F.cr_sent)) {    /* keys still down from another track: let go there first, then this track's
                                                         * (a type key goes to the track chosen at its press: 442) */
                F.cr_phys = 0, F.crk = 0;
                cr_sync();
            }
            F.cr_trk = C.trk;
            F.cr_phys |= (uint8_t)(1u << CR_BIT[k]), F.crk |= (uint8_t)(1u << k);
            cr_sync();
        } else {
            F.cr_root = key_pitch_chrom(k);
            pad_on(k, F.cr_root, vel);
        }
        break;
    }
    (void)b;
}

static void steps_key(int w, int down, int vel)          /* a white key as the Move's step button; F1 held: Copy, F2: Delete */
{
    if (!down)                                          /* a step's own release went to the Move before this (F.wstep, F3, 372): a release here is of a press
                                                         * that pressed no step (a pad picked with B11, a list's wait), so it does nothing; a release never
                                                         * calls note_mode() (the sixth review R10, docs/M0-AUDIT.md 408) */
        return;
    if (down && F.btn[FM1_B_OCTDN] && !F.copy_sent)
        move_cc(CC_COPY, 127), F.copy_sent = 1;
    if (down && F.btn[FM1_B_OCTUP] && !F.del_sent)
        move_cc(CC_DELETE, 127), F.del_sent = 1;
    if (down && (F.btn[FM1_B_OCTDN] || F.btn[FM1_B_OCTUP]))
        F.bused[F.btn[FM1_B_OCTDN] ? FM1_B_OCTDN : FM1_B_OCTUP] = 1;
    if (!c_shift())                                     /* the Move's Shift on, held by GLO or latched: the white key is the Move's Shift + that step in the
                                                         * Move's state as it is, no Note Mode put before it (the sixth review R6, docs/M0-AUDIT.md 405;
                                                         * latched, 413); without it, Note Mode first (350) */
        note_mode();
    move_note(N_STEP0 + w, down ? (vel ? vel : 100) : 0);
    F.wstep = (uint16_t)(down ? F.wstep | 1u << w : F.wstep & ~(1u << w));
}

static void sx_device_key(int s, int b, int down)      /* among the returns (Y2, 341): a black key is the return's effect or modulator, as a track's device */
{
    int dk[10];
    const int n = sx_keys(s, dk);
    if (!down) {
        if (F.dkey && b == F.dkb) {                     /* (the key that set it, not the box it names now: F2, 371) */
            if (F.dlist && C.ov)
                move_click(CC_JOG_CLICK);
            else if (F.dagain && !F.dused)
                sx_page_next(s);
            F.dkey = 0, F.dlist = 0, F.dagain = 0;
        }
        return;
    }
    if (b >= n)
        return;
    const int box = dk[b];
    const fd_dev *d = sx_box_dev(s, box);
    note_mode();                                        /* (Session Mode among the returns: Note Mode, still among them; a return's page as it is: Y1) */
    if (F.btn[FM1_B_OCTDN]) {                           /* F1: the first copies it, another puts the copy there (the Move's Copy and a press on it) */
        F.bused[FM1_B_OCTDN] = 1;
        if (!F.copied_dev) {
            C.sxsel[s] = (uint8_t)box, C.sxin[s] = 1, F.half = 0;
            if (!F.copy_sent)
                move_cc(CC_COPY, 127), F.copy_sent = 1;
            move_click(CC_JOG_CLICK);
            F.copied_dev = 1;
        } else
            c_fm1_sx_paste(s, box);
        return;
    }
    if (F.btn[FM1_B_OCTUP]) {                           /* F2: taken out, pressed twice (the Move's Delete and a press on it) */
        F.bused[FM1_B_OCTUP] = 1;
        if (F.del_dv != box + 1 || F.now - F.del_t > 3000) {
            F.del_dv = box + 1, F.del_t = F.now;
            say("Delete %s? Press again", d ? d->say : "the device");
            return;
        }
        F.del_dv = 0;
        C.sxsel[s] = (uint8_t)box, C.sxin[s] = 1, F.half = 0;
        if (!F.del_sent)
            move_cc(CC_DELETE, 127), F.del_sent = 1;
        move_click(CC_JOG_CLICK);
        return;
    }
    F.dkey = box + 1, F.dkb = b, F.dused = 0, F.dagain = box == C.sxsel[s] && C.sxin[s] == 2;     /* (again only when already inside its pages; marked, 1, it goes in: F4, 373) */
    if (F.dagain)
        return;
    C.sxsel[s] = (uint8_t)box, C.sxin[s] = 2, F.half = 0;    /* (in its pages, so the Move's knobs are its own on a mixer page too) */
    say("%s%s", d ? d->say : "", sx_box_off(s, box) ? ", off" : "");
}

/* among the returns, a box of the return's own chain shown as a track's device is by ENV and LFO: its macros' or a modulator's page, or the
 * modulators' + marked; the hidden track's chosen device left alone (F5, 374) */
static void sx_box_show(int s, int box)
{
    const fd_dev *d = sx_box_dev(s, box);
    C.sxsel[s] = box, C.sxin[s] = box == SXB_MODADD ? 1 : 2, F.half = 0;
    if (box != SXB_MODADD)
        *sxb_pg(s, box) = 0;
    say("%s", d ? d->say : "Add a modulator");
}
static void device_key(int b, int down)                 /* a black key in TRACK, STEPS, TRANSPORT: a device */
{
    if (fm1_sx() >= 0) {                                /* (among the returns: the return's own, Y2) */
        sx_device_key(fm1_sx(), b, down);
        return;
    }
    const int t = C.trk;
    int dk[10];
    const int n = dev_keys(t, dk, 0);
    if (!down) {
        if (F.dkey && b == F.dkb) {                     /* (the key that set it, not the box it names now: F2, 371) */
            if (F.dlist && C.ov)                        /* a list opened while it was held: what it points at, loaded */
                move_click(CC_JOG_CLICK);
            else if (F.dagain && !F.dused)              /* the chosen one's key clicked again: its next page (on the release, as Fizz's) */
                page_next();
            F.dkey = 0, F.dlist = 0, F.dagain = 0;
        }
        return;
    }
    if (b >= n)
        return;
    const int dv = dk[b];
    const fd_dev *d = dev_of(t, dv);
    if (F.btn[FM1_B_OCTDN]) {                           /* F1: the first black key copies its device, another puts the copy there */
        F.bused[FM1_B_OCTDN] = 1;
        if (!F.copied_dev) {
            C.dev[t] = dv, C.indev[t] = 0, F.half = 0;
            if (!F.copy_sent)
                move_cc(CC_COPY, 127), F.copy_sent = 1;
            move_click(CC_JOG_CLICK);                   /* Copy and a press at the chain: that device copied */
            F.copied_dev = 1;
        } else
            c_fm1_dev_paste(dv);
        return;
    }
    if (F.btn[FM1_B_OCTUP]) {                           /* F2: a device deleted, pressed twice */
        F.bused[FM1_B_OCTUP] = 1;
        if (F.del_dv != dv + 1 || F.now - F.del_t > 3000) {
            F.del_dv = dv + 1, F.del_t = F.now;
            say("Delete %s? Press again", d ? d->say : "the device");
            return;
        }
        F.del_dv = 0;
        C.dev[t] = dv, C.indev[t] = 0, F.half = 0;
        if (!F.del_sent)
            move_cc(CC_DELETE, 127), F.del_sent = 1;
        move_click(CC_JOG_CLICK);                       /* Delete and a press at the chain: taken out */
        return;
    }
    F.dkey = dv + 1, F.dkb = b, F.dused = 0, F.dagain = dv == C.dev[t];
    if (F.dagain)
        return;
    C.dev[t] = dv, C.indev[t] = 0, F.half = 0;
    if (has_view(t, dv) && (dv >= DV_NBELT || C.page[t][dv] <= 0))
        view_set(1);                                    /* a SCOPE chosen: its first page, the VIEW */
    note_mode();
    say("%s", d ? d->say : "");
}

static void mix_key(int b, int down)                    /* MIX: B1-B8 the tracks. Tap selects, a second tap within 300 ms solos, held mutes */
{
    if (b >= 8)
        return;
    static const uint8_t BLK[8] = {1, 3, 5, 8, 10, 13, 15, 17};
    const int k = BLK[b];
    if (down)
        return;
    if (F.now - F.kt[k] >= FD_HOLD_MS) {
        c_fm1_cmd(FC_TRACK_MUTE, b, -1, !P.t[b].mute, 0, 0, 0);
        say("Track %d %s", b + 1, P.t[b].mute ? "muted" : "unmuted");
    } else if (F.now - F.tap_t[b] < 300) {
        c_fm1_cmd(FC_TRACK_SOLO, b, -1, !P.t[b].solo, 0, 0, 0);
        say("Track %d %s", b + 1, P.t[b].solo ? "soloed" : "not soloed");
        F.tap_t[b] = 0;
    } else {
        F.tap_t[b] = F.now;
        if (b != C.trk)
            c_fm1_cmd(FC_TRACK_CHOOSE, -1, -1, b, 0, 0, 0);
        say("Track %d", b + 1);
    }
}

static void b11_key(int down)                           /* B11, the second shift: a click flips the keys, held the step view */
{
    const int t = fm1_lo();                               /* (the lane owner's clip: a return's too, 328) */
    if (down) {
        int hs[16];
        if (c_held_steps(hs)) {                         /* a step held, then B11: that step's locks gone */
            c_fm1_cmd(FC_PARAM_UNLOCK, t, c_lo_sel(t), -1, hs[0], 0, 0);
            say("Step %d reset", hs[0] % 16 + 1);
            F.kused[25] = 1;
        }
        return;
    }
    if (!F.kused[25] && F.now - F.kt[25] < FD_HOLD_MS) {
        for (int k = 0; k < 27; k++)
            if (F.key[k] && white_of(k) >= 0 && F.key_pitch[k] >= 0)
                pad_off(k);
        F.keys_on = !F.keys_on;
        say(F.keys_on ? "Keys play" : "Keys are steps");
    }
}

static void key_event(int k, int down, int vel)
{
    const int w = white_of(k), b = black_of(k), t = C.trk;
    if (down == F.key[k])
        return;
    F.key[k] = (uint8_t)down;
    if (!down && k < 7 && (F.crk >> k & 1)) {           /* a key that put a CHORALROOT type key down lets it go at its release, whatever is shown: in a
                                                         * view with no layout too (the sixth review's reader of 407, docs/M0-AUDIT.md 411) */
        cr_type_up(k);
        return;
    }
    if (F.kdead >> k & 1) {                             /* let go by a view change while held: its release does nothing (R5, 407) */
        F.kdead &= ~(1u << k);
        if (!down)
            return;
    }
    if (down)
        F.kt[k] = F.now, F.kused[k] = 0;
    if (!down && F.key_pitch[k] >= 0) {                 /* a key let go always ends its own note, whatever is shown at the release (Y4, 340) */
        pad_off(k);
        return;
    }
    if (!down && w >= 0 && (F.wstep >> w & 1)) {        /* .. and a white key that pressed a step lets that step go, whatever is shown now (F3, 372) */
        F.wstep &= (uint16_t)~(1u << w);
        move_note(N_STEP0 + w, 0);
        return;
    }
    if (F.btn[FM1_B_SEL] && down && F.now - F.bt[FM1_B_SEL] >= FD_HOLD_MS)
        return;                                         /* the layout list open: the keys wait */
    const int lay = lay_active();
    if (lay != LAY_NONE) {
        layout_key(lay, k, down, vel);
        return;
    }
    if (F.view == FM1_V_KEYS) {                         /* all 27 keys play the chosen track, F3 at octave 3 */
        if (down)
            pad_on(k, key_pitch_chrom(k), vel);
        else
            pad_off(k);
        return;
    }
    if (b == 10) {
        b11_key(down);
        return;
    }
    if (b >= 0) {
        if (b11_down() && b < 8 && F.view != FM1_V_BROWSE) {    /* B11 + B1-B8: the page (Fizz) */
            F.kused[25] = 1;
            if (down) {
                const fd_clip *c = c_clip();
                C.spage[fm1_lo()] = b;                    /* past the clip's end: a new page, as the Move's arrows show one (the lane owner's, 328) */
                say(b >= c->pages ? "Page %d, new" : "Page %d", b + 1);
            }
            return;
        }
        switch (F.view) {
        case FM1_V_MIX: mix_key(b, down); return;
        case FM1_V_SESSION:
            if (b >= 8)
                return;
            if (down) {
                F.held_trk = b + 1;
                if (F.btn[FM1_B_GLO])
                    c_fm1_cmd(FC_LAUNCH, b, -1, 0, 0, 0, 0);      /* Shift + a track key: that track stops */
                else if (b != t) {
                    c_fm1_cmd(FC_TRACK_CHOOSE, -1, -1, b, 0, 0, 0);
                    say("Track %d", b + 1);
                }
            } else if (F.held_trk == b + 1)
                F.held_trk = 0;
            return;
        case FM1_V_BROWSE: return;
        case FM1_V_FX:                                  /* B1-B3: return A, return B, the master */
            if (down && b < 3) {
                F.bus = b, F.fxhalf = 0;
                bus_show();
                fm1_say_view();
            }
            return;
        case FM1_V_STEPS:
            if (fm1_lo() >= FD_NT) {                      /* among the returns: no notes; a step held, refused in the Move's words (328) */
                if (down && c_held_steps(0))
                    lo_no(SL_NOTE);
                return;
            }
            if (P.t[t].type != TY_KIT) {                /* a melodic track: B1-B10 notes of the scale; a step held: that note in or out of it */
                const int k = BLACK_K[b];
                if (!down) {
                    pad_off(k);
                    return;
                }
                const int p = key_pitch_scale(b);
                int hs[16];
                const int nh = c_held_steps(hs);
                if (nh) {
                    for (int i = 0; i < nh && !c_fm1_hush(); i++)       /* (stopped at a REC_BUSY refusal: 477) */
                        c_fm1_cmd(FC_NOTE_TOGGLE, t, c_lo_sel(t), hs[i], p, 0, 0);
                    say("%s%d on step %d", FD_NOTE_NAME[p % 12], p / 12 - 2, hs[0] % 16 + 1);
                } else
                    pad_on(k, p, 100);
                return;
            }
            if (down && P.t[t].type == TY_KIT) {        /* a kit: B1-B8 its pads, eight at a time; B9 / B10 the eight before / after */
                const int sel = P.t[t].pad_sel & (FD_NPAD - 1), bank = sel / 8;
                const int to = b < 8 ? bank * 8 + b : b == 8 ? (bank > 0 ? sel - 8 : sel) : (bank < FD_NPAD / 8 - 1 ? sel + 8 : sel);
                if (to != sel)
                    c_fm1_cmd(FC_PAD_SELECT, t, -1, to, 0, 0, 0);
                if (b < 8)
                    say("Pad %d, %s", to + 1, c_pad_name(t, to));
                else
                    say("Pads %d to %d", to / 8 * 8 + 1, to / 8 * 8 + 8);
            }
            return;
        default: device_key(b, down); return;
        }
    }
    /* the white keys */
    if (b11_down() && (lo_kit(fm1_lo()) || fm1_sx() >= 0) && F.view != FM1_V_SESSION && F.view != FM1_V_BROWSE) {
        F.kused[25] = 1;                                /* B11 held on a kit: the white keys pick the pad, silently (the view's kit, as drawn) */
        if (down && fm1_sx() >= 0)                      /* among the returns: no pads to pick, refused in the Move's words (Y3, 340) */
            c_lo_refuse("NO PADS", "It has no pads to choose");
        else if (down) {
            const int pad = (P.t[t].pad_sel & 16) + w;
            c_fm1_cmd(FC_PAD_SELECT, t, -1, pad, 0, 0, 0);
            say("Pad %d, %s", pad + 1, c_pad_name(t, pad));
        }
        return;
    }
    if (F.view == FM1_V_SESSION) {                      /* the white keys: scenes 1-16; with a track key held, that track's clip */
        if (!down)
            return;
        if (F.held_trk)
            c_fm1_cmd(FC_LAUNCH, F.held_trk - 1, w, 0, 0, 0, 0);
        else
            c_fm1_cmd(FC_SCENE, -1, -1, w, 0, 0, 0);
        say(F.held_trk ? "Track %d, clip %d" : "Scene %d", F.held_trk ? F.held_trk : w + 1, w + 1);
        return;
    }
    if (F.view == FM1_V_BROWSE)
        return;
    if (F.keys_on && !F.btn[FM1_B_OCTDN] && !F.btn[FM1_B_OCTUP]) {   /* B11 clicked: the keys play the scale */
        if (down)
            pad_on(k, key_pitch_scale(w), vel);
        else
            pad_off(k);
        return;
    }
    steps_key(w, down, vel);                            /* TRACK, STEPS, MIX, TRANSPORT: the Move's step buttons */
}

static void octave(int d)
{
    F.oct = F.oct + d < 0 ? 0 : F.oct + d > 7 ? 7 : F.oct + d;
    say("Octave %d", F.oct);
}

static void button_event(int b, int down)
{
    const int was = F.btn[b];
    F.btn[b] = (uint8_t)down;
    if (down && !was)
        F.bt[b] = F.now, F.bused[b] = 0;
    if (b == FM1_B_GLO) {                               /* GLO is Shift: the Move's own, and its map shown once held */
        if (!down && F.bused[FM1_B_GLO])                /* a GLO press used for any FM-1 combo is a used Shift press: it never counts toward the double
                                                         * click that latches the Move's Shift (the second reader, docs/M0-AUDIT.md 443) */
            C.shift.used = 1;
        move_cc(CC_SHIFT, down ? 127 : 0);
        F.shift_down = down, F.shift_t = F.now;
        if (!down)
            F.shift_map = 0;
        return;
    }
    if (b == FM1_B_PLAY) {
        move_cc(CC_PLAY, down ? 127 : 0);
        return;
    }
    if (b == FM1_B_REC) {
        move_cc(F.btn[FM1_B_GLO] ? CC_CAPTURE : CC_REC, down ? 127 : 0);
        return;
    }
    const int shift = F.btn[FM1_B_GLO];
    if (b == FM1_B_OCTDN || b == FM1_B_OCTUP) {         /* F1 / F2 (Fizz): a tap the octave; held, copy and move; both, F3 */
        const int up1 = b == FM1_B_OCTUP, other = up1 ? FM1_B_OCTDN : FM1_B_OCTUP;
        if (down && !was) {
            if (F.btn[other]) {                         /* F3: every note ends */
                F.bused[FM1_B_OCTDN] = F.bused[FM1_B_OCTUP] = 1;
                release_all();
                F.btn[b] = 1;
                c_fm1_panic();
            } else if (shift) {                         /* Shift + F1 undo, Shift + F2 redo */
                F.bused[b] = 1;
                c_fm1_cmd(FC_UNDO, -1, -1, up1, 0, 0, 0);
                say(up1 ? "Redo" : "Undo");
            } else if (F.view == FM1_V_BROWSE) {        /* a list: F1 back, F2 OK */
                F.bused[b] = 1;
                move_click(up1 ? CC_JOG_CLICK : CC_BACK);
            } else if (F.view == FM1_V_KEYS || lay_active() != LAY_NONE) {
                F.bused[b] = 1;                         /* KEYS and a layout: the octave, at once */
                octave(up1 ? 1 : -1);
            }
            return;
        }
        if (!down && was) {
            if (!up1 && F.copy_sent)                    /* (the paste is F1's own while held: no paste left waiting after it) */
                move_cc(CC_COPY, 0), F.copy_sent = 0, C.cb_armed = 0;
            if (up1 && F.del_sent)
                move_cc(CC_DELETE, 0), F.del_sent = 0;
            if (!up1)
                F.copied_dev = 0;
            if (!F.bused[b] && F.now - F.bt[b] < FD_HOLD_MS)
                octave(up1 ? 1 : -1);                   /* a tap: the octave of the keys (Fizz) */
        }
        return;
    }
    if (b == FM1_B_SEL) {                               /* the layout key: click turns the track's on or off, held picks it */
        const int t = C.trk;
        if (down && !was) {
            F.pick = F.layout[t];
            return;
        }
        if (!down && was) {
            if (F.now - F.bt[b] >= FD_HOLD_MS || F.bused[b]) {
                release_all();
                F.layout[t] = F.pick, F.lay_on[t] = F.pick != LAY_NONE;
                say("Layout for track %d: %s", t + 1, LAY_SAY[F.pick]);
            } else if (F.layout[t] == LAY_NONE || !lay_ok(t, F.layout[t]))
                say("No layout for track %d. Hold SEL to choose one", t + 1);
            else {
                release_all();
                F.lay_on[t] = !F.lay_on[t];
                say("%s %s", LAY_SAY[F.layout[t]], F.lay_on[t] ? "on" : "off");
            }
        }
        return;
    }
    if (!down || was)
        return;
    switch (b) {
    case FM1_B_HOME: go(F.view == FM1_V_TRACK ? FM1_V_KEYS : FM1_V_TRACK); break;
    case FM1_B_SEQ: go(F.view == FM1_V_STEPS ? FM1_V_SESSION : FM1_V_STEPS); break;
    case FM1_B_EDIT: go(FM1_V_MIX); break;
    case FM1_B_ARP: go(FM1_V_TRANSPORT); break;
    case FM1_B_SAVE:
        if (shift) {
            C.proj_ask = PROJ_SAVE;
            say("Saving the project");
        } else
            go(FM1_V_BROWSE);
        break;
    case FM1_B_ENV:                                     /* the track's macros; among the returns the return's own (F5, 374) */
        go(FM1_V_TRACK);
        if (fm1_sx() >= 0)
            sx_box_show(fm1_sx(), SXB_MACS);
        else
            c_fm1_macros();
        break;
    case FM1_B_LFO: {                                   /* its modulators: the first, or their +; among the returns the return's own (F5, 374) */
        if (F.view == FM1_V_FX)                         /* out of FX first: inside it the Move's mixer is on a return's page, so whose view it is
                                                         * is asked after leaving it, as ENV does (the sixth review R1, docs/M0-AUDIT.md 400); the
                                                         * view said once below, with what LFO chose (414) */
            go_to(FM1_V_TRACK, 0);
        if (fm1_sx() >= 0) {
            go(FM1_V_TRACK);
            sx_box_show(fm1_sx(), mm_mod_n(&P.sxm[fm1_sx()]) ? SXB_MOD0 : SXB_MODADD);
            break;
        }
        int ch[NCHAIN];
        const int n = c_chain(C.trk, ch);
        for (int i = 0; i < n; i++)
            if (DV_MOD_SLOT(ch[i]) >= 0 || ch[i] == DV_MODADD) {
                C.dev[C.trk] = ch[i], C.indev[C.trk] = 0, F.half = 0;
                break;
            }
        go(FM1_V_TRACK);
        break;
    }
    case FM1_B_FX: go(FM1_V_FX); break;                /* the buses: return A, return B, the master */
    default: break;
    }
}

static int swing_at(void)               /* the chosen clip's SWING function: its place, -1 none (the lane owner's clip, 328) */
{
    const fd_clip *c = c_clip();
    for (int i = 0; i < c->nf; i++)
        if (c->fn[i].kind == LF_SWING)
            return i;
    return -1;
}
static void track_by(int d)                             /* PRESETS: the track (round 2); among the returns the return or the master (379) */
{
    /* 379's walk only in the views that show a return as a track; FX (whose bus puts the Move on a return's mixer page), MIX and SESSION walk
     * the tracks as before 379 (the sixth review R3, R8's SELECT, docs/M0-AUDIT.md 402) */
    if (fm1_sx() >= 0 && F.view != FM1_V_FX && F.view != FM1_V_MIX && F.view != FM1_V_SESSION) {
        const int s = fm1_sx() + (d > 0 ? 1 : -1);
        if (s < 0 || s > 2)                             /* (at an end: nothing, as at the tracks' ends) */
            return;
        release_all();
        c_fm1_sx_choose(s);
        F.half = 0;
        return;
    }
    const int to = C.trk + (d > 0 ? 1 : -1);
    if (to < 0 || to >= FD_NT)
        return;
    release_all();
    c_fm1_cmd(FC_TRACK_CHOOSE, -1, -1, to, 0, 0, 0);
    F.half = 0;
    const char *nm = P.t[to].name[0] ? P.t[to].name : "";
    say("Track %d%s%s", to + 1, nm[0] ? ", " : "", nm);
}

static void encoder_event(int e, int d)
{
    const int t = C.trk;
    if (F.btn[FM1_B_SEL] && e == FM1_E_SELECT) {        /* SEL held: SELECT walks the layouts this track can have */
        F.bused[FM1_B_SEL] = 1;
        int p = F.pick;
        for (int i = 0; i < LAY_N; i++) {
            p = (p + (d > 0 ? 1 : LAY_N - 1)) % LAY_N;
            if (lay_ok(t, p))
                break;
        }
        F.pick = p;
        say("%s", LAY_SAY[p]);
        return;
    }
    if (F.dkey && (e == FM1_E_ALGO || e == FM1_E_PRESETS) && (F.view == FM1_V_TRACK || F.view == FM1_V_TRANSPORT)) {
        const int want = e == FM1_E_ALGO ? 1 : 2;       /* a device's key held: ALGORITHM what can replace it, PRESETS its presets */
        F.dused = 1;
        if (F.dlist != want || !C.ov) {
            if (C.ov)
                move_click(CC_BACK);
            F.dlist = (fm1_sx() >= 0 ? c_fm1_sx_list(fm1_sx(), F.dkey - 1, want == 2) : c_fm1_dev_list(F.dkey - 1, want == 2)) ? want : 0;     /* (a return's effect's: Y2) */
            if (F.dlist)
                steps_let_go();                         /* (a list opened from the FM-1 lets its held steps go, only once it is open: the Move marks them let go
                                                         * with no click: R7, 406; the sixth review's reader, 412) */
            if (!F.dlist)
                say(want == 2 ? "No presets for this device" : "Nothing can replace this device here");
        } else
            move_turn(CC_JOG, d);
        return;
    }
    if (F.btn[FM1_B_GLO] && (e == FM1_E_SELECT || e == FM1_E_ALGO || e == FM1_E_PRESETS)) {
        if (e == FM1_E_SELECT) {                        /* Shift + SELECT: the tempo */
            c_fm1_cmd(FC_TEMPO, -1, -1, 0, 0, 0, fmaxf(20, fminf(300, P.bpm + (float)d)));
            say("Tempo: %.0f", (double)P.bpm);
        } else {                                        /* Shift + ALGORITHM the scale, Shift + PRESETS the root (Fizz) */
            const int sc = e == FM1_E_ALGO ? ((int)P.scale + (d > 0 ? 1 : FD_NSCALE - 1)) % FD_NSCALE : P.scale,
                      rt = e == FM1_E_PRESETS ? (scale_root() + (d > 0 ? 1 : 11)) % 12 : scale_root();
            c_fm1_cmd(FC_KEY, -1, -1, rt, sc, 0, 0);
            say("Key: %s %s", FD_NOTE_NAME[P.root % 12], FD_SCALE_NAME[P.scale % FD_NSCALE]);
        }
        return;
    }
    if (e == FM1_E_SELECT) {
        if (F.dkey && fm1_sx() >= 0 && (F.view == FM1_V_TRACK || F.view == FM1_V_STEPS || F.view == FM1_V_TRANSPORT)) {
            const int s = fm1_sx(), box = F.dkey - 1;  /* among the returns: its effect moves along its chain, the Move's Shift and wheel (Y2); a modulator keeps its place */
            F.dused = 1;
            if (box >= 1 && box <= m_sx_n(&P, s)) {
                C.sxsel[s] = (uint8_t)box, C.sxin[s] = 1;
                move_cc(CC_SHIFT, 127);
                move_turn(CC_JOG, d);
                move_cc(CC_SHIFT, 0);
                F.dkey = C.sxsel[s] + 1;
            }
            return;
        }
        if (F.dkey && (F.view == FM1_V_TRACK || F.view == FM1_V_STEPS || F.view == FM1_V_TRANSPORT)) {
            C.dev[t] = F.dkey - 1, C.indev[t] = 0;      /* a device's key held: SELECT moves it along the chain (Fizz's MIDI effects) */
            F.dused = 1;
            move_cc(CC_SHIFT, 127);
            move_turn(CC_JOG, d);
            move_cc(CC_SHIFT, 0);
            F.dkey = C.dev[t] + 1;
            return;
        }
        switch (F.view) {
        case FM1_V_TRACK:
            page_walk(d);                               /* SELECT: the pages, and on into the next device (the owner, 13 December) */
            break;
        case FM1_V_BROWSE: move_turn(CC_JOG, d); break;
        case FM1_V_STEPS:
            s_bank = (s_bank + (d > 0 ? 1 : nbank() - 1)) % nbank();      /* SELECT: the bank of four knobs */
            if (bank_id(s_bank) == BK_LANE)
                say("LANE, pad %d: length, rate, direction, sequencer", (P.t[t].pad_sel & (FD_NPAD - 1)) + 1);
            else if (bank_id(s_bank) == BK_NOTES)
                say("NOTES: the lowest note, then three more over it");
            else {
                const int8_t *bk = BANK_OF(s_bank);
                say("%s: %s, %s%s%s%s%s", BANK_NAME_OF(s_bank), SL_SAY[bk[0]], SL_SAY[bk[1]], bk[2] >= 0 ? ", " : "",
                    bk[2] >= 0 ? SL_SAY[bk[2]] : "", bk[3] >= 0 ? ", " : "", bk[3] >= 0 ? SL_SAY[bk[3]] : "");
            }
            break;
        case FM1_V_MIX: track_by(d); break;
        case FM1_V_FX: {
            const int to = F.bus + (d > 0 ? 1 : -1);
            if (to >= 0 && to < 3) {
                F.bus = to, F.fxhalf = 0;
                bus_show();
                fm1_say_view();
            }
            break;
        }
        case FM1_V_SESSION: {
            const int to = F.scene_top + (d > 0 ? 4 : -4);
            if (to >= 0 && to <= FD_NC - 4) {
                F.scene_top = to;
                say("Scenes %d to %d", to + 1, to + 4);
            }
            break;
        }
        default: break;
        }
        return;
    }
    if (e == FM1_E_ALGO && F.view == FM1_V_FX) {        /* FX: the bus's knobs 1-4, or 5-8 */
        fd_target g;
        const int to = d > 0 ? 1 : 0;
        if (to != F.fxhalf && (to == 0 || c_target(4, &g))) {
            F.fxhalf = to;
            say("Knobs %d to %d", to * 4 + 1, to * 4 + 4);
        }
        return;
    }
    if (e == FM1_E_ALGO) {
        if (F.view == FM1_V_TRACK && fm1_sx() >= 0) {  /* among the returns: the return's chain, its wheel at the chain (Y2); the Move's mode left as it is (F1, 370) */
            if (!C.ov && !c_held_steps(0) && c_sx_strip() >= 0)
                C.sxin[c_sx_strip()] = 1;
            move_turn(CC_JOG, d);
            F.half = 0;
        } else if (F.view == FM1_V_TRACK) {             /* ALGORITHM walks the chain, as the wheel does at the chain (on a tracks' mixer page the Move's wheel: its pages, F1, 370) */
            if (!C.ov && !c_held_steps(0) && C.mode == MODE_NOTE && !C.mixer)     /* (only where the Move's wheel walks the chain, Note Mode with no
                                                                                     * mixer: any mixer page of either mode, the clips' page too, leaves
                                                                                     * C.indev alone: R9, 404; 414; Session Mode, 441) */
                C.indev[t] = 0;
            move_turn(CC_JOG, d);
            F.half = 0;
        }
        return;
    }
    if (e == FM1_E_PRESETS) {                           /* the track, everywhere but a list; in BROWSE its tab */
        if (F.view != FM1_V_BROWSE)
            track_by(d);
        else {
            static const char *const TABS[5] = {"Synths", "Kits", "Effects", "MIDI effects", "Presets"};
            F.btab = (F.btab + (d > 0 ? 1 : 4)) % 5;
            say("%s", TABS[F.btab]);                    /* (the tab's name first, then what its list says or why there is none: R2, 401) */
            c_fm1_browse(F.btab, fm1_sx());
            if (C.ov)
                steps_let_go();                         /* (412) */
        }
        return;
    }
    const int k = e - FM1_E_K1;                         /* K1-K4 */
    if (F.dkey && k == 3 && (F.view == FM1_V_TRACK || F.view == FM1_V_TRANSPORT)) {
        if (fm1_sx() >= 0)                              /* a device's key held, K4: it on or off (a return's own among the returns, Y2) */
            c_fm1_sx_power(fm1_sx(), F.dkey - 1);
        else
            c_fm1_dev_power(F.dkey - 1);
        F.dused = 1;
        return;
    }
    switch (F.view) {
    case FM1_V_TRACK: {
        fd_target g;
        if (track_knob(k, &g)) {                        /* (what its cell shows; the Move's mode, page, bank and mixer left as they are: F1, 370) */
            move_turn(CC_KNOB1 + F.half * 4 + k, clicks(g.p, d));
            F.last_knob = k, F.banner_t = on_view() ? F.now + 1200 : 0, F.val_t = F.now + 1500;
            if (on_view()) {                            /* the VIEW: the value said over the picture for a moment */
                char num[16], unit[8], sp[64];
                par_text(g.p, c_target_get(&g), num, unit, sp);
                snprintf(F.banner, sizeof F.banner, "%s %s%s%s", c_par_label(&g), num, unit[0] ? " " : "", unit);
            }
        }
        break;
    }
    case FM1_V_STEPS: step_turn(k, d); break;
    case FM1_V_MIX: mix_turn(k, d); break;
    case FM1_V_FX: {
        fd_target g;
        bus_show();
        if (c_target(F.fxhalf * 4 + k, &g)) {
            move_turn(CC_KNOB1 + F.fxhalf * 4 + k, clicks(g.p, d));
            F.last_knob = k;
        }
        break;
    }
    case FM1_V_KEYS:
        if (k == 0)
            octave(d > 0 ? 1 : -1);
        else if (k == 1 || k == 2) {
            const int sc = k == 1 ? (int)P.scale + (d > 0 ? 1 : -1) : P.scale, rt = k == 2 ? (scale_root() + (d > 0 ? 1 : 11)) % 12 : scale_root();
            if (sc >= 0 && sc < FD_NSCALE)
                c_fm1_cmd(FC_KEY, -1, -1, rt, sc, 0, 0);
            say("Key: %s %s", FD_NOTE_NAME[P.root % 12], FD_SCALE_NAME[P.scale % FD_NSCALE]);
        } else {
            F.vel_fixed = d < 0;
            say(F.vel_fixed ? "Velocity fixed" : "Velocity by touch");
        }
        break;
    case FM1_V_TRANSPORT:
        if (k == 0) {
            c_fm1_cmd(FC_TEMPO, -1, -1, 0, 0, 0, fmaxf(40, fminf(240, P.bpm + (float)d * (F.btn[FM1_B_GLO] ? 0.1f : 1.0f))));
            say("Tempo: %.1f", (double)P.bpm);
        } else if (k == 2) {
            c_fm1_cmd(FC_METRONOME, -1, -1, d > 0, 0, 0, 0);
            say(P.metro ? "Click on" : "Click off");
        } else if (k == 1) {                            /* SWING: the chosen clip's SWING function (the engine's swing is a clip's) */
            const int t = fm1_lo(), cl = c_lo_sel(t);
            int at = swing_at();
            if (at < 0 && d > 0)
                c_fm1_cmd(FC_FN, t, cl, 0, 0, LF_SWING, 0), at = swing_at();
            if (at < 0)
                break;
            const fd_fninfo *fi = &FD_LF[LF_SWING];
            const int v = c_clip()->fn[at].amt + d, to = v < fi->min ? fi->min : v > fi->max ? fi->max : v;
            c_fm1_cmd(FC_FN, t, cl, 3, at, to, 0);
            say("Swing: %d%%", to);
        } else {                                        /* QUANT: recorded notes on their steps exactly, or as played */
            C.set_recq = d > 0;
            c_fm1_cmd(FC_HOST_SET, -1, -1, 0, C.set_recq, 0, 0);
            say(C.set_recq ? "Record quantize on" : "Record quantize off");
        }
        break;
    default: break;
    }
}

void fm1_event(const fm1_ev *e)
{
    faces_init();
    if (F.btn[FM1_B_GLO] && ((e->kind == FM1_EV_KEY && e->down) || (e->kind == FM1_EV_BUTTON && e->down && e->id != FM1_B_GLO) ||
                             (e->kind == FM1_EV_ENCODER && e->value)))
        F.bused[FM1_B_GLO] = 1;                         /* (GLO used: something pressed or turned while it is held, 443) */
    c_fm1_ev(1, e->kind == FM1_EV_ENCODER ? e->id : -1);       /* (one gesture: a REC_BUSY refusal in it said once, nothing after it: 477) */
    switch (e->kind) {
    case FM1_EV_KEY:
        if (e->id < 27)
            key_event(e->id, e->down, e->value);
        break;
    case FM1_EV_BUTTON:
        if (e->id < FM1_NB)
            button_event(e->id, e->down);
        break;
    case FM1_EV_ENCODER:
        if (e->id < FM1_NE && e->value)
            encoder_event(e->id, e->value);
        break;
    case FM1_EV_MASTER:
        c_fm1_cmd(FC_MASTER, -1, -1, 0, 0, 0, (float)e->value / 1023.0f);
        break;
    default: break;
    }
    c_fm1_ev(0, -1);
}

/* ------------------------------------------------------------------ drawing */
static void top(int t, const char *title, float level)    /* t: a lane owner; a return's or the master's letter where a track's number is */
{
    char s[32];
    fillr(0, 0, 13, 11, RGB(lo_hex(t)));
    snprintf(s, sizeof s, "%s", t >= FD_NT + 2 ? "M" : t == FD_NT + 1 ? "B" : t == FD_NT ? "A" : "");
    if (t < FD_NT)
        snprintf(s, sizeof s, "%d", t + 1);
    text_c(6, 2, s, PAPER, F_SANS);
    snprintf(s, sizeof s, "%s", title);
    fit(s, 80, F_SANS);
    text(16, 2, s, INK, F_SANS, 1);
    chip(99, 1, level);
}
static void top_bar(const char *title, const char *right, uint16_t bar)
{
    fillr(0, 0, G, 11, bar);
    text(4, 2, title, PAPER, F_SANS, 1);
    if (right && *right)
        text_r(116, 2, right, PAPER, F_SANS);
}

typedef struct { char label[12], value[12]; float v; int on, lock; } cell;
static void knob_row(int y, cell *c, int n, uint16_t hue)
{
    int ws[4], sum = 0;
    int need = 3 * (n + 1);                         /* the labels and values as they are, with room between */
    for (int i = 0; i < n; i++) {
        const int lw = tw(c[i].label, F_SILK, 1) + (c[i].lock ? 6 : 0), vw = tw(c[i].value, F_SANS, 1);
        need += lw > vw ? (lw > 15 ? lw : 15) : (vw > 15 ? vw : 15);
    }
    if (need > G - 4) {                             /* too much for one row: four equal places, each label and value cut to its
                                                       own with room either side, so no two run together */
        const int slot = (G - 4) / n;
        for (int i = 0; i < n; i++) {
            fit(c[i].label, slot - 5 - (c[i].lock ? 6 : 0), F_SILK), fit(c[i].value, slot - 4, F_SANS);
            const int cx = 2 + slot * i + slot / 2;
            if (c[i].on) {
                text_c(cx, y - 1, c[i].label, DIM, F_SILK);
                if (c[i].lock) {
                    const int lx = cx + tw(c[i].label, F_SILK, 1) / 2 + 3;
                    rect(lx + 1, y + 1, 1, 1, INK), rect(lx, y + 2, 3, 1, INK), rect(lx + 1, y + 3, 1, 1, INK);
                }
                knob(cx - 6, y + 7, c[i].v, c[i].lock ? INK : hue);
                text_c(cx, y + 22, c[i].value, INK, F_SANS);
            } else
                knob(cx - 6, y + 7, 0, GREY);
        }
        return;
    }
    for (int i = 0; i < n; i++) {
        int w = tw(c[i].label, F_SILK, 1) + (c[i].lock ? 6 : 0);
        const int vw = tw(c[i].value, F_SANS, 1);
        ws[i] = w > 15 ? w : 15;
        if (vw > ws[i])
            ws[i] = vw;
        sum += ws[i];
    }
    const float gap = (float)(G - 4 - sum) / (float)(n + 1);
    float x = 2 + gap;
    for (int i = 0; i < n; i++) {
        const int cx = (int)lroundf(x) + ws[i] / 2;
        if (c[i].on) {
            text_c(cx, y - 1, c[i].label, DIM, F_SILK);
            if (c[i].lock) {
                const int lx = cx + tw(c[i].label, F_SILK, 1) / 2 + 3;
                rect(lx + 1, y + 1, 1, 1, INK), rect(lx, y + 2, 3, 1, INK), rect(lx + 1, y + 3, 1, 1, INK);
            }
            knob(cx - 6, y + 7, c[i].v, c[i].lock ? INK : hue);
            text_c(cx, y + 22, c[i].value, INK, F_SANS);
        } else
            knob(cx - 6, y + 7, 0, GREY);                /* a knob with no job here: dark */
        x += (float)ws[i] + gap;
    }
}
static void cell_of(cell *c, const fd_target *g)
{
    char num[16], unit[8], sp[64];
    const float raw = c_target_get(g);
    par_text(g->p, raw, num, unit, sp);
    snprintf(c->label, sizeof c->label, "%s", c_par_label(g));
    snprintf(c->value, sizeof c->value, unit[0] ? "%s %s" : "%s", num, unit);
    fit(c->label, 30, F_SILK), fit(c->value, 30, F_SANS);
    c->v = par_norm(g->p, raw), c->on = 1;
}

static gfx icon_g;
static void well_icon(int x, int y, int w, int h, const fd_target *g, uint16_t hue, uint32_t now)
{
    /* the parameter's own picture, the one the Move's knob card draws (core/icons.c), in the panel's colour */
    const float raw = c_target_get(g);
    const int iw = w - 2 > GW ? GW : w - 2, ih = h - 2 > GH ? GH : h - 2;
    g_clear(&icon_g);
    fd_icon(&icon_g, g->p->picto, 0, 0, iw, ih, par_norm(g->p, raw), raw, (float)(now % 4000) / 4000.0f, C.trk);
    for (int j = 0; j < ih; j++)
        for (int i = 0; i < iw; i++)
            if (g_get(&icon_g, i, j))
                px(x + 1 + i, y + 1 + j, hue);
}

static int pic_well(int x, int y, int w, int h, uint16_t hue);
static int dev_pic(int x, int y, int w, int h, int t, int dv, uint16_t hue)
{
    const int sl = DV_INS_SLOT(dv), k = sl >= 0 ? P.t[t].ins[sl] : -1;
    if ((k != IN_EQ8 && k != IN_SCOPE && k != IN_SPECTRUM) || !c_fm1_dev_pic(&icon_g, t, dv))
        return 0;
    return pic_well(x, y, w, h, hue);
}
static int sx_pic(int x, int y, int w, int h, int s, uint16_t hue)     /* among the returns: the chosen box's, as the Move draws it on its page (Y7, 354) */
{
    const int box = C.sxsel[s], k = box >= 1 && box <= m_sx_n(&P, s) ? m_sx_kind(&P, s, box - 1) : -1;
    if ((k != IN_EQ8 && k != IN_SCOPE && k != IN_SPECTRUM) || !c_fm1_sx_pic(&icon_g, s, box))
        return 0;
    return pic_well(x, y, w, h, hue);
}
static int pic_well(int x, int y, int w, int h, uint16_t hue)
{
    /* the Move's picture (128 x 64, its lines at rows 13 to 63) shrunk into the well: a dot lit where any of the
     * dots it covers is, so a one-dot line survives */
    const int iw = w - 2, ih = h - 2;
    for (int j = 0; j < ih; j++) {
        const int y0 = 13 + j * 51 / ih, y1e = 13 + (j + 1) * 51 / ih, y1 = y1e > y0 ? y1e : y0 + 1;   /* (larger than the picture: each dot its nearest) */
        for (int i = 0; i < iw; i++) {
            const int x0 = i * 128 / iw, x1e = (i + 1) * 128 / iw, x1 = x1e > x0 ? x1e : x0 + 1;
            int on = 0;
            if (ih > 51)                                /* enlarged (the VIEW): the nearest dot, so a dither stays a dither */
                on = g_get(&icon_g, x0, y0);
            else
                for (int yy = y0; yy < y1 && !on; yy++)
                    for (int xx = x0; xx < x1 && !on; xx++)
                        on = g_get(&icon_g, xx, yy);
            if (on)
                px(x + 1 + i, y + 1 + j, hue);
        }
    }
    return 1;
}

/* the VIEW (the owner, 13 December): SCOPE's or SPECTRUM's picture over the FM-1's whole screen, drawn at its own size
 * and shaped as the Move's: its full height, its middle across, the sides cut off (ui.c c_fm1_view_pic) */
static int dev_pic_cover(int t, int dv, uint16_t hue)
{
    static uint8_t bits[G * G];                         /* drawn at the FM-1's own size (the owner, 13 December), not the Move's enlarged */
    if (!c_fm1_view_pic(bits, G, t, dv))
        return 0;
    for (int j = 0; j < G; j++)
        for (int i = 0; i < G; i++)
            if (bits[j * G + i])
                px(i, j, hue);
    return 1;
}

static void keybelt(int y, int t)       /* the chain as the black keys: each box its key's number over it, a line of its kind's colour */
{
    int dk[10];
    const int sx = fm1_sx(), n = sx >= 0 ? sx_keys(sx, dk) : dev_keys(t, dk, 0);    /* (among the returns: the return's chain, Y2) */
    int x = 2, want = 0;
    for (int i = 0; i < n; i++) {                       /* the names as they are, if they all fit; else each its share */
        const fd_dev *d = sx >= 0 ? sx_box_dev(sx, dk[i]) : dev_of(t, dk[i]);
        const int w = tw(d ? d->name : "?", F_SILK, 1) + 4;
        want += (w < 11 ? 11 : w) + 1;
    }
    const int share = n ? (G - 3) / n - 1 : 0;
    for (int i = 0; i < n && x < G; i++) {
        const int dv = dk[i], on = sx >= 0 ? dv == C.sxsel[sx] : dv == C.dev[t];
        const fd_dev *d = sx >= 0 ? sx_box_dev(sx, dv) : dev_of(t, dv);
        char nm[12], kb[4];
        snprintf(nm, sizeof nm, "%s", d ? d->name : "?");
        if (want > G - 3)
            fit(nm, share - 4, F_SILK);
        int w = want > G - 3 ? share : tw(nm, F_SILK, 1) + 4;
        w = w < 11 ? 11 : w;
        const uint16_t hue = sx < 0 ? dev_hue(dv) : sxb_mod(sx, dv) >= 0 ? RGB(0x9b7bff) : CYAN;     /* (a return's effects are audio effects) */
        snprintf(kb, sizeof kb, "B%d", i + 1);
        text_c(x + w / 2, y - 8, kb, on ? INK : DIM, F_SANS);
        fillr(x, y, w, 9, on ? hue : OFF);
        if (!on)
            rect(x, y + 8, w, 1, hue);
        text(x + 2, y + 1, nm, on ? PAPER : DIM, F_SILK, 1);
        x += w + 1;
    }
}

static void draw_view(uint32_t now)
{
    const int t = C.trk;
    const uint16_t hue = trk_col(t);
    const fd_dev *d = c_dev(t);
    char s[32];
    if (!dev_pic_cover(t, C.dev[t], hue)) {
        snprintf(s, sizeof s, "%s", d ? d->name : "VIEW");
        text_c(60, 50, s, DIM, F_SANS);
        text_c(60, 62, "NO PICTURE", DIM, F_SANS);
    }
    if (now < F.banner_t && F.banner[0]) {              /* a knob turned, or the page reached: said for a moment */
        snprintf(s, sizeof s, "%s", F.banner);
        fit(s, 100, F_SANS);
        const int w = tw(s, F_SANS, 1) + 10;
        fillr(60 - w / 2, 104, w, 13, PANEL);
        box(60 - w / 2, 104, w, 13, hue);
        text_c(60, 107, s, INK, F_SANS);
    }
}

static void draw_track(uint32_t now)
{
    if (on_view()) {
        draw_view(now);
        return;
    }
    const int t = C.trk, lo = fm1_lo(), sx = fm1_sx();  /* (among the returns: the return's name, colour, chosen box and pages, Y2) */
    const uint16_t hue = RGB(lo_hex(lo));
    const fd_dev *d = sx >= 0 ? sx_box_dev(sx, C.sxsel[sx]) : c_dev(t);
    int hs[16];
    const fd_page *pg = view_page();
    const int held = c_held_steps(hs);
    char s[48];
    if (held) {
        snprintf(s, sizeof s, "STEP %d HELD", hs[0] + 1);
        char n[8];
        snprintf(n, sizeof n, "%d", held);
        top_bar(s, n, GREEN);
    } else {
        if (sx >= 0)
            snprintf(s, sizeof s, "%s", lo_name(lo));
        else
            snprintf(s, sizeof s, "%s", P.t[t].dname[0] ? P.t[t].dname : P.t[t].name[0] ? P.t[t].name : d ? d->name : "");
        top(lo, s, lo_meter(lo));
        if (F.keys_on) {                                /* the keys play: a green mark in the top bar */
            fillr(70, 1, 27, 9, GREEN);
            text_c(83, 2, "KEYS", PAPER, F_SILK);
        }
    }
    panel(0, 13, G, 82, hue);
    /* the top line (the owner, 13 December): the device's name; a page turned, for a moment, the page dots and the page's
     * name in its place (Fizz's dots first), so the two never draw over each other */
    if (now < F.banner_t) {
        int at;
        const int np = fm1_pages(&at), nd = np > 12 ? 12 : np;
        for (int i = 0; i < nd; i++)
            fillr(4 + i * 6, 16, 5, 5, i == (at < nd ? at : nd - 1) ? hue : OFF);
        snprintf(s, sizeof s, "%s", pg ? pg->name : "");
        fit(s, 112 - nd * 6, F_SILK);
        text(6 + nd * 6, 15, s, hue, F_SILK, 1);
    } else {
        snprintf(s, sizeof s, "%s", d ? d->name : "");
        fit(s, 108, F_SILK);
        text(4, 15, s, hue, F_SILK, 1);
    }
    well(4, 25, 112, 30, hue);
    cell c[4];
    fd_target g, focus;
    int have = 0;
    for (int k = 0; k < 4; k++) {
        memset(&c[k], 0, sizeof c[k]);
        if (track_knob(k, &g)) {
            cell_of(&c[k], &g);
            if (!have || k == F.last_knob)
                focus = g, have = 1;
        }
    }
    if (have) {
        char num[16], unit[8], sp[64];
        const int pic = sx < 0 ? dev_pic(4, 25, 112, 30, t, C.dev[t], hue) : sx_pic(4, 25, 112, 30, sx, hue);     /* EQ 8's whole curve, SCOPE's and SPECTRUM's picture (a return's too: Y7, 354) */
        if (!pic)
            well_icon(4, 25, 112, 30, &focus, hue, now);
        if (now < F.val_t) {                            /* the knob's name and value over the well only a moment after it turned, on every device (the owner, 13 December) */
            par_text(focus.p, c_target_get(&focus), num, unit, sp);
            snprintf(s, sizeof s, "%s %s%s%s", c_par_label(&focus), num, unit[0] ? " " : "", unit);
            fit(s, 106, F_SANS);
            fillr(6, 27, tw(s, F_SANS, 1) + 4, 9, WELL);
            text(8, 28, s, INK, F_SANS, 1);
        }
    } else if (sx >= 0)                                 /* a return's EQ 8 on its first page: its knobs are the chosen band's own (the Move's e8_knob), none a
                                                           target here; its curve is drawn all the same, as the Move draws it (Y7, 354) */
        sx_pic(4, 25, 112, 30, sx, hue);
    if (F.keys_on) {                                    /* the notes held, green, in the well */
        static const char *const NN[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
        s[0] = 0;
        for (int k = 0; k < 27; k++)
            if (F.key[k] && F.key_pitch[k] >= 0 && strlen(s) < 30) {
                char n[8];
                snprintf(n, sizeof n, "%s%s%d", s[0] ? " " : "", NN[F.key_pitch[k] % 12], F.key_pitch[k] / 12 - 2);
                strcat(s, n);
            }
        if (s[0]) {
            fit(s, 100, F_SANS);
            text_r(114, 46, s, GREEN, F_SANS);
        }
    }
    knob_row(60, c, 4, hue);
    keybelt(108, t);
}

static void draw_steps(void)
{
    const int t = fm1_lo();                               /* (the lane owner's: a return's or the master's among the returns, 328) */
    const fd_clip *c = c_clip();
    int hs[16];
    const int held = c_held_steps(hs), base = C.spage[t] * 16, play = Q.playing ? q_step(t) : -1;
    char s[32], r[16];
    snprintf(r, sizeof r, "CLIP %d", c_lo_sel(t) + 1);
    if (held) {
        snprintf(s, sizeof s, "STEP %d HELD", hs[0] + 1);
        top_bar(s, r, GREEN);
    } else if (t >= FD_NT) {                            /* its name where a track's number is: RETURN A, RETURN B, MASTER */
        fillr(0, 0, 13, 11, RGB(lo_hex(t)));
        text_c(6, 2, t >= FD_NT + 2 ? "M" : t == FD_NT ? "A" : "B", PAPER, F_SANS);
        snprintf(s, sizeof s, "%s STEPS", lo_name(t));
        fit(s, 80, F_SANS);
        text(16, 2, s, INK, F_SANS, 1);
        chip(99, 1, lo_meter(t));
    } else if (P.t[t].type == TY_KIT) {
        const int pad = P.t[t].pad_sel & (FD_NPAD - 1);
        snprintf(s, sizeof s, "PAD %d %s", pad + 1, c_pad_name(t, pad));
        top(t, s, d_meter(t));
    } else
        top(t, "STEPS", d_meter(t));
    if (s_bank >= nbank())
        s_bank = 0;
    panel(0, 13, G, 107, GREY);
    for (int i = 0; i < nbank(); i++)                   /* the banks, SELECT's: dots first, then the bank's name (as a device's pages) */
        fillr(4 + i * 6, 17, 5, 5, i == s_bank ? GREEN : OFF);
    text(6 + nbank() * 6, 16, BANK_NAME_OF(s_bank), GREEN, F_SILK, 1);
    /* the lane of the last knob turned: a bar a step, its height the value; a bipolar one from the middle. Among the returns a lane a return's
     * step has none of (VEL, NOTE) is drawn as LENGTH in its place: drawn only, the lane remembered is kept (Y5's look, docs/M0-AUDIT.md 349) */
    const int ln = lo_dark(s_lane) ? SL_LEN : s_lane;
    text_r(115, 16, SL_LAB[ln], DIM, F_SILK);
    const int topy = 29, bot = 71, mid = (topy + bot) / 2, bip = ln == SL_MICRO || ln == SL_AMOUNT;
    for (int i = 0; i < 16; i++) {
        const int cx = 4 + i * 7, s2 = base + i;
        int isheld = 0;
        for (int k = 0; k < held; k++)
            isheld |= hs[k] == s2;
        const uint16_t col = s2 == play || isheld ? INK : GREEN;
        float v;
        rect(cx, topy, 6, bot - topy, i % 4 ? WELL : OFF);
        const int kind = step_kind(t, c, s2);           /* drawn as the step view draws a step: a trig a block, with locks dimmer under a
                                                           white cap, a ghost dithered; no step a line at the foot */
        if (kind == SK_NONE || !ln_raw(ln, c, s2, &v)) {     /* (no step, or no value: a line at the foot) */
            rect(cx, bot - 2, 6, 2, isheld || s2 == play ? INK : GREY);
            continue;
        }
        const float f = ln_norm(ln, v);
        const uint16_t fill = col == INK ? INK : kind == SK_LOCKED ? mix565(0x4bd26b, 0x0b0d13, 0.45f) : col;
        int y0, h;
        if (bip) {
            const int y = topy + (int)((1 - f) * (float)(bot - topy));
            y0 = y < mid ? y : mid, h = abs(y - mid) + 1;
        } else
            h = (int)((float)(bot - topy) * fmaxf(0.05f, f)), y0 = bot - h;
        if (kind == SK_GHOST)
            dither(cx, y0, 6, h, fill);
        else
            rect(cx, y0, 6, h, fill);
        if (kind == SK_LOCKED)
            rect(cx, y0, 6, 2, INK);
    }
    const int np = c->pages < 1 ? 1 : c->pages;
    for (int i = 0; i < np && i < 16; i++)
        rect(4 + i * 10, 74, 8, 2, i == C.spage[t] ? GREEN : OFF);
    cell cl[4];                                         /* the bank's knobs, named always: the held step's values, else the track's own */
    memset(cl, 0, sizeof cl);
    for (int k = 0; k < 4; k++) {
        const int l = BANK_OF(s_bank)[k];
        if (l < 0)
            continue;
        float v;
        if (lo_dark(l)) {                               /* a return's step: no note, no velocity; the knob named, dark (328) */
            snprintf(cl[k].label, 12, "%s", l >= SL_C2 ? "-" : l == SL_NOTE && bank_id(s_bank) == BK_NOTES ? "LOW" : SL_LAB[l]);
            snprintf(cl[k].value, 12, "-");
            cl[k].on = 0;
            continue;
        }
        if (l >= SL_C2) {                               /* NOTES: the notes over the lowest */
            snprintf(cl[k].label, 12, "N%d", k + 1);
            chord_text(k, c, held ? hs[0] : -1, cl[k].value, 12);
            cl[k].v = 0.5f, cl[k].on = 1;
            continue;
        }
        if (l >= SL_N) {                                /* the lane bank */
            snprintf(cl[k].label, 12, "%s", SL_LANE_LAB[l - SL_LLEN]);
            lane_text(l, cl[k].value, 12);
            cl[k].v = 0.5f, cl[k].on = 1;
            continue;
        }
        snprintf(cl[k].label, 12, "%s", l == SL_NOTE && bank_id(s_bank) == BK_NOTES ? "LOW" : SL_LAB[l]);
        if (ln_raw(l, c, held ? hs[0] : -1, &v)) {
            ln_text(l, v, cl[k].value, 12);
            cl[k].v = ln_norm(l, v);
        } else
            snprintf(cl[k].value, 12, "-");
        cl[k].on = 1;
    }
    knob_row(84, cl, 4, GREEN);
}

static void draw_keys(void)
{
    const int t = C.trk;
    char s[40];
    top(t, "KEYS", d_meter(t));
    panel(0, 13, G, 107, GREEN);
    text(4, 15, "KEYS", GREEN, F_SILK, 1);
    /* the notes held, by name */
    static const char *const NN[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    s[0] = 0;
    for (int k = 0; k < 27; k++)
        if (F.key[k] && F.key_pitch[k] >= 0 && strlen(s) < 30) {
            char n[8];
            snprintf(n, sizeof n, "%s%s%d", s[0] ? " " : "", NN[F.key_pitch[k] % 12], F.key_pitch[k] / 12 - 2);
            strcat(s, n);
        }
    fit(s, 80, F_SANS);
    text_r(115, 15, s, INK, F_SANS);
    well(4, 25, 112, 40, GREEN);
    const int kx = 5 + (110 - (16 * 6 - 1)) / 2;
    for (int i = 0; i < 16; i++) {
        const int k = WHITE[i], p = 53 + k + (F.oct - 3) * 12;
        rect(kx + 6 * i, 27, 5, 36, F.key[k] ? GREEN : m_in_scale(p) ? INK : GREY);
    }
    for (int i = 0; i < 16; i++) {
        const int k = WHITE[i] + 1;
        if (i == 15 || white_of(k) >= 0)
            continue;
        const int x = kx + 6 * i + 4, p = 53 + k + (F.oct - 3) * 12;
        rect(x - 1, 27, 5, 22, WELL);
        rect(x, 27, 3, 21, F.key[k] ? GREEN : m_in_scale(p) ? DIM : OFF);
    }
    cell c[4];
    memset(c, 0, sizeof c);
    snprintf(c[0].label, 12, "OCT"), snprintf(c[0].value, 12, "%d", F.oct), c[0].v = F.oct / 7.0f, c[0].on = 1;
    snprintf(c[1].label, 12, "SCALE"), snprintf(c[1].value, 12, "%s", FD_SCALE_NAME[P.scale % FD_NSCALE]), c[1].v = P.scale / (float)(FD_NSCALE - 1), c[1].on = 1;
    snprintf(c[2].label, 12, "ROOT"), snprintf(c[2].value, 12, "%s", NN[P.root % 12]), c[2].v = P.root / 11.0f, c[2].on = 1;
    snprintf(c[3].label, 12, "VEL"), snprintf(c[3].value, 12, F.vel_fixed ? "FIXED" : "TOUCH"), c[3].v = F.vel_fixed ? 0 : 1, c[3].on = 1;
    knob_row(72, c, 4, GREEN);
}

static void draw_mix(void)
{
    const int t = C.trk;
    char s[48], num[16], unit[8], sp[64];
    top(t, "MIX", d_meter(FD_NT));
    panel(0, 13, G, 107, GREEN);
    text(4, 15, "MIX", GREEN, F_SILK, 1);
    const fd_dev *mx = dev_of(t, DV_MIX);
    par_text(&mx->par[MX_LEVEL], P.t[t].level, num, unit, sp);
    snprintf(s, sizeof s, "TRACK %d  %s %s", t + 1, num, unit);
    text_r(115, 15, s, DIM, F_SILK);
    for (int i = 0; i < FD_NT; i++) {               /* the eight tracks: at most eight strips (the owner) */
        const int x = 4 + i * 14, topy = 25, bot = 64;
        meter(x, topy, 6, bot - topy, d_meter(i));
        rect(x + 8, topy, 2, bot - topy, WELL);
        const int fy = bot - (int)(P.t[i].level * (float)(bot - topy)) - 2;
        rect(x + 6, fy < topy ? topy : fy, 6, 3, INK);
        const int on = !P.t[i].mute;
        fillr(x, 67, 12, 10, on ? trk_col(i) : OFF);
        snprintf(s, sizeof s, "%d", i + 1);
        text_c(x + 6, 69, s, on ? PAPER : DIM, F_SANS);
        if (i == t)
            box(x - 1, 66, 14, 12, INK);
    }
    static const int ID[4] = {MX_LEVEL, MX_PAN, MX_S1, MX_S2};
    static const char *const LAB[4] = {"LEVEL", "PAN", "SEND1", "SEND2"};
    cell c[4];
    for (int k = 0; k < 4; k++) {
        const float v = dev_get(t, DV_MIX, ID[k]);
        par_text(&mx->par[ID[k]], v, num, unit, sp);
        snprintf(c[k].label, 12, "%s", LAB[k]);
        snprintf(c[k].value, 12, unit[0] && strcmp(unit, "DB") ? "%s %s" : "%s", num, unit);
        fit(c[k].value, 30, F_SANS);
        c[k].v = par_norm(&mx->par[ID[k]], v), c[k].on = 1, c[k].lock = 0;
    }
    knob_row(82, c, 4, GREEN);
}

static void draw_session(void)
{
    const int t = C.trk;
    char s[32];
    top(t, "SESSION", d_meter(FD_NT));
    panel(0, 13, G, 107, YELLOW);
    text(4, 15, "CLIPS", YELLOW, F_SILK, 1);
    snprintf(s, sizeof s, "SCENES %d-%d", F.scene_top + 1, F.scene_top + 4);
    text_r(115, 15, s, DIM, F_SILK);
    for (int r = 0; r < 4; r++)
        for (int k = 0; k < FD_NT; k++) {
            const int cl = F.scene_top + r, x = 5 + k * 14, y = 27 + r * 14;
            if (!c_clip_has(k, cl)) {
                fillr(x, y, 12, 12, OFF);
                continue;
            }
            const int arr = c_arr_plays(k, cl) && Q.tr[k].queued == -1;     /* (the arranger plays it: as at rest, a blue edge, as on the page: 566) */
            const int playing = Q.playing && Q.tr[k].clip == cl && !arr, queued = Q.tr[k].queued == cl,
                      stopping = Q.tr[k].queued == -2 && Q.tr[k].clip == cl;
            if (playing && !stopping) {
                fillr(x, y, 12, 12, trk_col(k));
                for (int dd = 0; dd < 4; dd++)
                    rect(x + 4 + dd, y + 2 + dd, 1, 8 - 2 * dd, INK);
            } else if (queued) {
                fillr(x, y, 12, 12, mix565(trk_hex(k), 0x0b0d13, 0.4f)), box(x, y, 12, 12, INK);
            } else
                fillr(x, y, 12, 12, mix565(trk_hex(k), 0x0b0d13, stopping ? 0.55f : 0.25f));
            if (arr)
                box(x, y, 12, 12, mix565(0x2f6bff, 0x2f6bff, 1));
        }
    for (int k = 0; k < FD_NT; k++)
        rect(5 + k * 14, 24, 12, 2, k == t ? INK : PANEL);
    int playing_scene = -1;
    for (int i = 0; i < FD_NC; i++) {
        const int has = c_scene_has(i);                 /* (the returns' and the master's clips too: V3, 331) */
        if (Q.playing && c_scene_playing(i))
            playing_scene = i;
        fillr(4 + i * 7, 86, 6, 6, i == playing_scene ? INK : has ? DIM : OFF);
        if (i >= F.scene_top && i < F.scene_top + 4)
            rect(4 + i * 7, 93, 6, 1, YELLOW);
    }
    const int sc = playing_scene >= 0 ? playing_scene : F.scene_top;
    snprintf(s, sizeof s, "SCENE %d  %s", sc + 1, P.scene[sc]);
    fit(s, 112, F_SANS);
    text(4, 99, s, INK, F_SANS, 1);
}

static void draw_browse(void)
{
    char s[64], lab[40], val[24];
    top(C.trk, C.ov ? c_ov_title() : "BROWSE", 0);
    panel(0, 13, G, 107, CYAN);
    if (F.view == FM1_V_BROWSE) {                       /* its tabs, PRESETS's (the mock-up's) */
        static const char *const TAB[5] = {"SYN", "KIT", "FX", "MFX", "PRE"};
        int x = 3;
        for (int i = 0; i < 5; i++) {
            const int w = tw(TAB[i], F_SILK, 1) + 6;
            button(x, 15, w, 9, TAB[i], i == F.btab, CYAN);
            x += w + 2;
        }
    }
    if (!C.ov) {
        text(6, 30, "NOTHING OPEN", DIM, F_SANS, 1);
        return;
    }
    const int tabs = F.view == FM1_V_BROWSE, rows = tabs ? 6 : 7, y0 = tabs ? 29 : 17;
    const int first = C.ov_sel < 3 ? 0 : C.ov_sel - 3 + rows > C.ov_n ? (C.ov_n - rows < 0 ? 0 : C.ov_n - rows) : C.ov_sel - 3;
    for (int i = 0; i < rows && first + i < C.ov_n; i++) {
        const int row = first + i, y = y0 + i * 14, on = row == C.ov_sel;
        if (on)
            fillr(3, y - 2, 114, 13, CYAN);
        if (c_ov_split(row, lab, sizeof lab, val, sizeof val) && val[0]) {
            fit(lab, 70, F_SANS), fit(val, 40, F_SILK);
            text(6, y + 1, lab, on ? PAPER : INK, F_SANS, 1);
            text_r(114, y + 1, val, on ? PAPER : DIM, F_SILK);
        } else {
            c_ov_item(row, s, sizeof s);
            fit(s, 108, F_SANS);
            text(6, y + 1, s, on ? PAPER : INK, F_SANS, 1);
        }
    }
    if (C.ov_n > rows)
        rect(117, 15 + (C.ov_n > 1 ? C.ov_sel * 88 / (C.ov_n - 1) : 0), 1, 12, CYAN);
}

static void draw_fx(uint32_t now)
{
    /* the buses (the owner's map: FX): return A, return B and the master as three blocks over B1-B3, the one shown
     * lit; its knobs, four at a time, as the Move's mixer pages have them */
    const int t = C.trk;
    char s[40];
    bus_show();
    top(t, "FX", d_meter(FD_NT));
    panel(0, 13, G, 94, CYAN);
    for (int b = 0; b < 3; b++) {
        const fd_dev *d = b == 2 ? dev_of(t, DV_MASTER) : m_return_dev(&P, b);
        snprintf(s, sizeof s, "%s", b == 2 ? "MASTER" : d ? d->name : "");
        fit(s, 36, F_SILK);
        const int x = 2 + b * 39;
        fillr(x, 16, 38, 9, b == F.bus ? CYAN : OFF);
        text_c(x + 19, 17, s, b == F.bus ? PAPER : DIM, F_SILK);
    }
    well(4, 28, 112, 30, CYAN);
    cell c[4];
    fd_target g, focus;
    int have = 0;
    for (int k = 0; k < 4; k++) {
        memset(&c[k], 0, sizeof c[k]);
        if (c_target(F.fxhalf * 4 + k, &g)) {
            cell_of(&c[k], &g);
            if (!have || k == F.last_knob)
                focus = g, have = 1;
        }
    }
    if (have) {
        char num[16], unit[8], sp[64];
        well_icon(4, 28, 112, 30, &focus, CYAN, now);
        par_text(focus.p, c_target_get(&focus), num, unit, sp);
        snprintf(s, sizeof s, "%s %s%s%s", c_par_label(&focus), num, unit[0] ? " " : "", unit);
        fit(s, 106, F_SANS);
        fillr(6, 30, tw(s, F_SANS, 1) + 4, 9, WELL);
        text(8, 31, s, INK, F_SANS, 1);
    }
    knob_row(62, c, 4, CYAN);
    snprintf(s, sizeof s, "KNOBS %d-%d", F.fxhalf * 4 + 1, F.fxhalf * 4 + 4);
    text(4, 110, s, DIM, F_SILK, 1);
}

static void draw_transport(void)
{
    char s[32];
    const int64_t tk = Q.tick < 0 ? 0 : Q.tick;
    top(fm1_lo(), "TRANSPORT", d_meter(FD_NT));         /* (the chip of whose clip SWING is: a return's among the returns, Y5, 342) */
    panel(0, 13, G, 107, GREY);
    well(4, 17, 112, 33, GREY);
    snprintf(s, sizeof s, "%.1f", (double)P.bpm);
    text(8, 21, s, INK, F_SANS, 3);
    text_r(112, 37, "BPM", DIM, F_SILK);
    snprintf(s, sizeof s, "BAR %d.%d.%d", (int)(tk / FD_BAR) + 1, (int)(tk % FD_BAR / (4 * FD_STEP)) + 1, (int)(tk % (4 * FD_STEP) / FD_STEP) + 1);
    text(8, 54, s, INK, F_SANS, 1);
    button(4, 64, 26, 11, "PLAY", Q.playing, GREEN);
    button(32, 64, 22, 11, "REC", Q.rec, REC);
    button(56, 64, 28, 11, "CLICK", P.metro, YELLOW);
    for (int b = 0; b < 4; b++)                         /* the link: up while drawn */
        rect(98 + b * 4, 72 - b * 2, 3, 3 + b * 2, CYAN);
    cell c[4];
    memset(c, 0, sizeof c);
    snprintf(c[0].label, 12, "BPM"), snprintf(c[0].value, 12, "%.0f", (double)P.bpm), c[0].v = (P.bpm - 40) / 200, c[0].on = 1;
    snprintf(c[2].label, 12, "CLICK"), snprintf(c[2].value, 12, P.metro ? "ON" : "OFF"), c[2].v = P.metro, c[2].on = 1;
    {
        const int at = swing_at();
        const int sw = at >= 0 ? c_clip()->fn[at].amt : 0;
        snprintf(c[1].label, 12, "SWING");
        at >= 0 ? snprintf(c[1].value, 12, "%d%%", sw) : snprintf(c[1].value, 12, "OFF");
        c[1].v = (float)sw / 100.0f, c[1].on = 1;
    }
    snprintf(c[3].label, 12, "QUANT"), snprintf(c[3].value, 12, C.set_recq ? "ON" : "OFF"), c[3].v = C.set_recq, c[3].on = 1;
    knob_row(82, c, 4, ORANGE);
}

static void draw_shift(void)
{
    static const char *const R[9][2] = {{"F1 / F2", "UNDO / REDO"}, {"SAVE", "SAVE PROJECT"}, {"HOME", "SETTINGS"},
                                         {"SELECT", "TEMPO"}, {"ALGO", "SCALE"}, {"PRESETS", "ROOT"},
                                         {"KNOB", "FINE"}, {"WHITE", "GHOST STEP"}, {"REC", "CAPTURE"}};
    top_bar("SHIFT (GLO)", "", YELLOW);
    panel(0, 13, G, 107, YELLOW);
    for (int i = 0; i < 9; i++) {
        const int y = 16 + i * 11;
        button(4, y, 38, 9, R[i][0], 0, YELLOW);
        text(46, y + 1, R[i][1], INK, F_SANS, 1);
    }
}

/* ------------------------------------------------------------------ the step view (round 2): B11, F1 or F2 held */
static int step_kind(int t, const fd_clip *c, int s)
{
    if (c_step_on(t, c, s)) {
        for (int i = 0; i < c->nl; i++)
            if (c->l[i].step == s)
                return SK_LOCKED;
        return SK_TRIG;
    }
    const fd_trig *g = &c->t[s];
    return g->gvel || g->glen || g->gmicro ? SK_GHOST : SK_NONE;
}
static void dither(int x, int y, int w, int h, uint16_t c)   /* one ink, half its dots: the page's one-ink dither (a ghost is see-through) */
{
    for (int j = y; j < y + h; j++)
        for (int i = x; i < x + w; i++)
            if (((i + j) & 1) == 0)
                px(i, j, c);
}
static void pages_grid(int y, int t, const fd_clip *c, uint16_t hue)
{
    /* the clip's pages as a 4 x 2 grid of square boxes over B1-B8, each its page's 16 steps as dots: a page never
     * reads as a track. The page shown edged white, the others grey, past the clip's length an empty dark square;
     * the playing page has a white bar under it */
    const int np = c->pages < 1 ? 1 : c->pages, play = q_step(t), box_ = 22, gap = 5, vgap = 2;
    const int x0 = (G - (4 * box_ + 3 * gap)) / 2;
    for (int p = 0; p < 8; p++) {
        const int x = x0 + (p % 4) * (box_ + gap), yy = y + (p / 4) * (box_ + vgap);
        if (p >= np) {
            fillr(x, yy, box_, box_, OFF);
            if (p == C.spage[t])
                box(x, yy, box_, box_, INK);
            continue;
        }
        fillr(x, yy, box_, box_, WELL);
        box(x, yy, box_, box_, p == C.spage[t] ? INK : GREY);
        for (int st = 0; st < 16; st++) {
            const int cx = x + 2 + (st % 4) * 5, cy = yy + 2 + (st / 4) * 5, k = step_kind(t, c, p * 16 + st);
            if (k == SK_GHOST)
                dither(cx, cy, 4, 4, hue);
            else
                rect(cx, cy, 4, 4, k == SK_TRIG ? hue : k == SK_LOCKED ? mix565(lo_hex(t), 0x0b0d13, 0.5f) : PANEL);
        }
        if (Q.playing && play >= 0 && play / 16 == p)
            rect(x + 3, yy + box_ + 1, box_ - 6, 1, INK);
    }
}
static void steps_row(int y, int h, int t, const fd_clip *c, uint16_t hue, int marks)
{
    /* the page's 16 steps, one over each white key: a trig a block, with locks dimmer under a white cap, a ghost the
     * block dithered, no step a line at the foot; the playing step white; copied or picked-up steps a yellow bar over */
    const int base = C.spage[t] * 16, play = Q.playing ? q_step(t) : -1;
    const int mine = C.cb_clip == t * FD_NC + c_lo_sel(t);
    for (int i = 0; i < 16; i++) {
        const int x = 4 + i * 7, s = base + i, k = step_kind(t, c, s), now_ = s == play;
        const uint16_t col = now_ ? INK : hue;
        if (k == SK_TRIG)
            rect(x, y, 6, h, col);
        else if (k == SK_LOCKED) {
            rect(x, y, 6, h, now_ ? INK : mix565(lo_hex(t), 0x0b0d13, 0.45f));
            rect(x, y, 6, 2, INK);
        } else if (k == SK_GHOST)
            dither(x, y, 6, h, col);
        else
            rect(x, y + h - 2, 6, 2, now_ ? INK : GREY);
        if (marks && mine && (C.cb_mark[(s / 32) & 7] >> (s % 32) & 1))
            rect(x, y - 3, 6, 2, YELLOW);
        if (marks && C.cb_cut && C.cb_trk == s)
            rect(x, y - 3, 6, 2, YELLOW);
    }
}
static void draw_stepview(int which)    /* 0 B11, 1 F1, 2 F2 */
{
    const int t = fm1_lo();                               /* (the lane owner's, 328) */
    const fd_clip *c = c_clip();
    const uint16_t hue = RGB(lo_hex(t));
    const int np = c->pages < 1 ? 1 : c->pages;
    char title[32], right[16];
    const int kit = which == 0 && lo_kit(t);
    if (kit) {
        const int pad = P.t[t].pad_sel & (FD_NPAD - 1);
        snprintf(title, sizeof title, "B11  PAD %d %s", pad + 1, c_pad_name(t, pad));
        fit(title, 84, F_SANS);
        snprintf(right, sizeof right, "%d/%d", C.spage[t] + 1, np);
    } else {
        snprintf(title, sizeof title, "%s", which == 0 ? "B11 HELD" : which == 1 ? "F1 COPY" : "F2 MOVE");
        if (which == 1 && C.cb_n && C.cb_clip == t * FD_NC + c_lo_sel(t))
            snprintf(right, sizeof right, "%d COPIED", C.cb_n);
        else if (which == 2 && C.cb_cut)
            snprintf(right, sizeof right, "1 IN HAND");
        else
            snprintf(right, sizeof right, "PAGE %d/%d", C.spage[t] + 1, np);
    }
    top_bar(title, right, YELLOW);
    panel(0, 13, G, 107, YELLOW);
    pages_grid(15, t, c, hue);
    if (kit) {
        for (int i = 0; i < 16; i++) {                  /* the pads, one over each white key: the chosen one white */
            const int pad = (P.t[t].pad_sel & 16) + i;
            fillr(4 + i * 7, 65, 6, 32, pad == (P.t[t].pad_sel & (FD_NPAD - 1)) ? INK : mix565(trk_hex(t), 0x0b0d13, 0.25f));
        }
        steps_row(102, 14, t, c, hue, 0);
        return;
    }
    static const char *const R[3][4][2] = {
        {{"B1-B8", "PAGE"}, {"CLICK", "KEYS / STEPS"}, {"STEP+", "RESET STEP"}, {"", ""}},
        {{"WHITE", "COPY, PASTE"}, {"BLACK", "COPY DEVICE"}, {"F1+F2", "PANIC"}, {"TAP", "OCTAVE DOWN"}},
        {{"WHITE", "CUT, DROP"}, {"BLACK", "DELETE DEVICE"}, {"F1+F2", "PANIC"}, {"TAP", "OCTAVE UP"}}};
    for (int i = 0; i < 4; i++) {
        if (!R[which][i][0][0])
            continue;
        const int y = 64 + i * 10;
        button(4, y, 38, 9, R[which][i][0], 0, YELLOW);
        text(46, y + 1, R[which][i][1], INK, F_SANS, 1);
    }
    steps_row(107, 10, t, c, hue, which != 0);
}

/* ------------------------------------------------------------------ SEL held: the track's layout */
static void draw_picker(void)
{
    static const char *const SUB[LAY_N] = {"DEVICES + NOTES", "27 KEYS", "16 PITCHES", "ON THIS TRACK"};
    char r[16];
    snprintf(r, sizeof r, "TRACK %d", C.trk + 1);
    top_bar("LAYOUT", r, YELLOW);
    panel(0, 13, G, 107, YELLOW);
    for (int i = 0; i < LAY_N; i++) {
        const int y = 20 + i * 20, ok_ = lay_ok(C.trk, i), on = i == F.pick;
        if (on)
            fillr(3, y - 2, 114, 16, YELLOW);
        text(6, y, LAY_NAME[i], on ? PAPER : ok_ ? INK : OFF, F_SANS, 1);
        text(6, y + 7, SUB[i], on ? PAPER : ok_ ? DIM : OFF, F_SILK, 1);
    }
}

/* ------------------------------------------------------------------ a layout on the keys, in TRACK */
static void keyboard_pic(int y, int h, int base_k)       /* the 27 keys as the KEYS view draws them */
{
    const int kx = 5 + (110 - (16 * 6 - 1)) / 2;
    for (int i = 0; i < 16; i++) {
        const int k = WHITE[i], p = key_pitch_chrom(k);
        rect(kx + 6 * i, y, 5, h, F.key[k] ? GREEN : m_in_scale(p) ? INK : GREY);
    }
    for (int i = 0; i < 15; i++) {
        const int k = WHITE[i] + 1;
        if (white_of(k) >= 0)
            continue;
        const int x = kx + 6 * i + 4, p = key_pitch_chrom(k);
        rect(x - 1, y, 5, h * 3 / 5, WELL);
        rect(x, y, 3, h * 3 / 5 - 1, F.key[k] ? GREEN : m_in_scale(p) ? DIM : OFF);
    }
    (void)base_k;
}
static void draw_layout(int l)
{
    const int t = C.trk;
    const uint16_t hue = trk_col(t);
    char s[40];
    static const char *const NN[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    if (l == LAY_CHROM) {
        top(t, "CHROMATIC", d_meter(t));
        panel(0, 13, G, 107, GREEN);
        snprintf(s, sizeof s, "OCTAVE %d", F.oct);
        text(4, 15, s, GREEN, F_SILK, 1);
        well(4, 25, 112, 40, GREEN);
        keyboard_pic(27, 36, 0);
        return;
    }
    if (l == LAY_DRUM) {
        top(t, "DRUM 16", d_meter(t));
        panel(0, 13, G, 107, hue);
        const int bank = P.t[t].pad_sel & 16;
        snprintf(s, sizeof s, "PADS %d-%d", bank + 1, bank + 16);
        text(4, 15, s, hue, F_SILK, 1);
        for (int i = 0; i < 16; i++) {
            const int k = WHITE[i];
            fillr(4 + i * 7, 30, 6, 60, F.key[k] ? INK : mix565(trk_hex(t), 0x0b0d13, 0.25f));
        }
        return;
    }
    /* CHORALROOT: the chord's name big, its notes under, the keybed's zones */
    const int sl = croot_slot(t);
    const int keys = sl >= 0 ? P.t[t].mblob[sl][0] & 255 : 0, ty = keys & 15;
    const int kind = ty & 1 ? 0 : ty & 2 ? 1 : ty & 4 ? 2 : ty & 8 ? 3 : -1;
    top(t, "CHORDS", d_meter(t));
    snprintf(s, sizeof s, "KEY %s", NN[P.root % 12]);
    fillr(62, 1, 34, 9, PAPER);
    text_r(95, 2, s, DIM, F_SANS);
    panel(0, 13, G, 107, YELLOW);
    well(4, 16, 112, 34, YELLOW);
    z_chord_name(keys, F.cr_root, kind, s, sizeof s);
    fit(s, 54, F_SANS);
    text(60 - tw(s, F_SANS, 2) / 2, 20, s, INK, F_SANS, 2);
    static const int8_t TY[4][3] = {{0, 3, 6}, {0, 3, 7}, {0, 4, 7}, {0, 5, 7}}, EX[4] = {9, 10, 11, 14};
    char nl[48] = "";
    int nn = 0;
    for (int i = 0; i < (kind >= 0 ? 3 : 1); i++)
        nn += snprintf(nl + nn, sizeof nl - (size_t)nn, "%s%s%d", nn ? " " : "", NN[(F.cr_root + (kind >= 0 ? TY[kind][i] : 0)) % 12], (F.cr_root + (kind >= 0 ? TY[kind][i] : 0)) / 12 - 2);
    for (int i = 0; i < 4 && kind >= 0; i++)
        if (keys >> (4 + i) & 1)
            nn += snprintf(nl + nn, sizeof nl - (size_t)nn, " %s%d", NN[(F.cr_root + EX[i]) % 12], (F.cr_root + EX[i]) / 12 - 2);
    fit(nl, 106, F_SANS);
    text_c(60, 39, nl, DIM, F_SANS);
    const int kx = 5 + (110 - (16 * 6 - 1)) / 2;
    for (int i = 0; i < 16; i++) {                      /* F3-B3 the extensions (orange), C4 up the roots */
        const int k = WHITE[i];
        const uint16_t c = F.key[k] ? GREEN : i < 4 ? (keys >> (4 + i) & 1 ? ORANGE : mix565(0xf07a28, 0x0b0d13, 0.6f)) : INK;
        rect(kx + 6 * i, 54, 5, 34, c);
    }
    for (int i = 0; i < 15; i++) {
        const int k = WHITE[i] + 1;
        if (white_of(k) >= 0)
            continue;
        const int x = kx + 6 * i + 4, bt = black_of(k);
        rect(x - 1, 54, 5, 20, WELL);
        rect(x, 54, 3, 19, F.key[k] ? GREEN : bt < 3 ? (keys >> bt & 1 || (bt > 0 && keys & 8) ? YELLOW : mix565(0xf2d22e, 0x0b0d13, 0.6f)) : DIM);
    }
    text(kx, 91, "6 M7 M7 9", ORANGE, F_SILK, 1);
    text(kx + 24, 100, "ROOTS", GREEN, F_SILK, 1);
    text(kx + 2, 109, "DIM MIN MAJ", YELLOW, F_SILK, 1);
}

void fm1_draw(uint16_t *out, uint32_t now)
{
    faces_init();
    F.now = now;
    if (F.shift_down && !F.shift_map && now - F.shift_t >= FD_HOLD_MS)
        F.shift_map = 1;
    rect(0, 0, G, G, PAPER);
    const int lay = lay_active(), plain = F.view != FM1_V_KEYS && F.view != FM1_V_BROWSE && lay == LAY_NONE;
    if (F.shift_map)
        draw_shift();
    else if (held_long(F.bt[FM1_B_SEL], F.btn[FM1_B_SEL]) || (F.btn[FM1_B_SEL] && F.bused[FM1_B_SEL]))
        draw_picker();
    else if (plain && held_long(F.kt[25], b11_down()))
        draw_stepview(0);
    else if (plain && F.view != FM1_V_SESSION && held_long(F.bt[FM1_B_OCTDN], F.btn[FM1_B_OCTDN]) && !F.btn[FM1_B_OCTUP])
        draw_stepview(1);
    else if (plain && F.view != FM1_V_SESSION && held_long(F.bt[FM1_B_OCTUP], F.btn[FM1_B_OCTUP]) && !F.btn[FM1_B_OCTDN])
        draw_stepview(2);
    else if (F.dlist && C.ov)                           /* a device's key held, its list open */
        draw_browse();
    else if (lay != LAY_NONE && F.view == FM1_V_TRACK)
        draw_layout(lay);
    else
        switch (F.view) {
        case FM1_V_TRACK: draw_track(now); break;
        case FM1_V_KEYS: draw_keys(); break;
        case FM1_V_STEPS: draw_steps(); break;
        case FM1_V_SESSION: draw_session(); break;
        case FM1_V_MIX: draw_mix(); break;
        case FM1_V_BROWSE: draw_browse(); break;
        case FM1_V_FX: draw_fx(now); break;
        default: draw_transport(); break;
        }
    if (out)
        fm1_expand(out);
}
void fm1_expand(uint16_t *out)          /* the page's 120 x 120 dots, each 2 x 2 of the FM-1's pixels: needs no lock (S is the FM-1's own) */
{
    for (int y = 0; y < FM1_H; y++)
        for (int x = 0; x < FM1_W; x++)
            out[y * FM1_W + x] = S[y >> 1][x >> 1];
}

/* ------------------------------------------------------------------ the lights */
void fm1_leds(uint8_t lv[FM1_NLED], int *green)
{
    const int t = C.trk;
    memset(lv, FM1_LED_OFF, FM1_NLED);
    static const int MODE_B[] = {FM1_B_HOME, FM1_B_SEQ, FM1_B_EDIT, FM1_B_SAVE, FM1_B_ARP, FM1_B_ENV, FM1_B_LFO};
    for (unsigned i = 0; i < sizeof MODE_B / sizeof MODE_B[0]; i++)
        lv[MODE_B[i]] = FM1_LED_DIM;
    const int v = F.view, lay = lay_active();
    lv[FM1_B_FX] = FM1_LED_DIM;
    lv[v == FM1_V_TRACK || v == FM1_V_KEYS ? FM1_B_HOME : v == FM1_V_STEPS || v == FM1_V_SESSION ? FM1_B_SEQ : v == FM1_V_MIX ? FM1_B_EDIT : v == FM1_V_BROWSE ? FM1_B_SAVE : v == FM1_V_FX ? FM1_B_FX : FM1_B_ARP] = FM1_LED_LIT;
    lv[FM1_B_GLO] = F.btn[FM1_B_GLO] ? FM1_LED_LIT : FM1_LED_DIM;
    lv[FM1_B_OCTDN] = F.btn[FM1_B_OCTDN] ? FM1_LED_LIT : FM1_LED_DIM;
    lv[FM1_B_OCTUP] = F.btn[FM1_B_OCTUP] ? FM1_LED_LIT : FM1_LED_DIM;
    lv[FM1_B_SEL] = F.btn[FM1_B_SEL] || lay != LAY_NONE ? FM1_LED_LIT : F.layout[t] != LAY_NONE && lay_ok(t, F.layout[t]) ? FM1_LED_DIM : FM1_LED_OFF;
    lv[FM1_B_PLAY] = Q.playing ? FM1_LED_LIT : FM1_LED_DIM;
    lv[FM1_B_REC] = Q.rec ? FM1_LED_LIT : FM1_LED_DIM;
    *green = Q.playing;
    const fd_clip *c = c_clip();                        /* (the steps' keys: the lane owner's clip, 328) */
    const int lo = fm1_lo();
    const int np = c->pages < 1 ? 1 : c->pages, b11 = b11_down() && v != FM1_V_KEYS && v != FM1_V_BROWSE && lay == LAY_NONE;
    int dk[10];
    const int sx = fm1_sx(), ndk = sx >= 0 ? sx_keys(sx, dk) : dev_keys(t, dk, 0);     /* (among the returns: the return's chain, Y2) */
    for (int k = 0; k < 27; k++) {
        const int w = white_of(k), b = black_of(k), id = FM1_NB + k;
        uint8_t l = FM1_LED_OFF;
        if (lay == LAY_CHROM || v == FM1_V_KEYS) {
            const int p = key_pitch_chrom(k);
            l = F.key[k] ? FM1_LED_LIT : p % 12 == P.root % 12 ? FM1_LED_MID : m_in_scale(p) ? FM1_LED_DIM : FM1_LED_OFF;
        } else if (lay == LAY_DRUM) {
            l = w < 0 ? FM1_LED_OFF : F.key[k] ? FM1_LED_LIT : FM1_LED_DIM;
        } else if (lay == LAY_CROOT) {
            const int sl = croot_slot(t), keys = sl >= 0 ? P.t[t].mblob[sl][0] & 255 : 0;
            static const int8_t BIT[7] = {4, 0, 5, 1, 6, 2, 7};
            if (k < 7)
                l = F.key[k] || keys >> BIT[k] & 1 ? FM1_LED_LIT : FM1_LED_DIM;
            else {
                const int p = key_pitch_chrom(k);
                l = F.key[k] ? FM1_LED_LIT : m_in_scale(p) ? FM1_LED_DIM : FM1_LED_FAINT;
            }
        } else if (b == 10) {                           /* B11: lit held, dim with the keys playing, faint else (Fizz) */
            l = F.key[k] ? FM1_LED_LIT : F.keys_on ? FM1_LED_DIM : FM1_LED_FAINT;
        } else if (b >= 0) {
            if (b11 && b < 8)                           /* B11 held: B1-B8 the clip's pages */
                l = b == C.spage[lo] ? FM1_LED_LIT : b < np ? FM1_LED_DIM : FM1_LED_OFF;
            else if (v == FM1_V_FX)
                l = b < 3 ? (b == F.bus ? FM1_LED_LIT : FM1_LED_DIM) : FM1_LED_OFF;
            else if (v == FM1_V_MIX || v == FM1_V_SESSION) {
                if (b < 8) {
                    int has = 0;
                    for (int cl = 0; cl < FD_NC; cl++)
                        has |= c_clip_has(b, cl);
                    l = b == t ? FM1_LED_LIT : P.t[b].mute ? FM1_LED_OFF : has ? FM1_LED_DIM : FM1_LED_FAINT;
                }
            } else if (v == FM1_V_STEPS) {             /* a kit: its pads, eight at a time; B9 / B10 the bank */
                if (lo >= FD_NT)                        /* among the returns: no notes, dark (328) */
                    l = FM1_LED_OFF;
                else if (P.t[t].type != TY_KIT)         /* a melodic track: notes of the scale */
                    l = b < 10 ? (F.key[k] ? FM1_LED_LIT : b % 7 == 0 ? FM1_LED_MID : FM1_LED_DIM) : l;
                else {
                    const int sel = P.t[t].pad_sel & (FD_NPAD - 1), pad = sel / 8 * 8 + b;
                    l = b < 8 ? (pad == sel ? FM1_LED_LIT : c_pad_pitch(t, pad) >= 0 ? FM1_LED_DIM : FM1_LED_FAINT)
                              : b == 8 ? (sel >= 8 ? FM1_LED_DIM : FM1_LED_OFF) : b == 9 ? (sel < FD_NPAD - 8 ? FM1_LED_DIM : FM1_LED_OFF) : l;
                }
            } else if (v != FM1_V_BROWSE && b < ndk)    /* the devices: the chosen lit, another there dim, none off */
                l = dk[b] == (sx >= 0 ? C.sxsel[sx] : C.dev[t]) ? FM1_LED_LIT : FM1_LED_DIM;
        } else if (v == FM1_V_SESSION) {
            l = Q.playing && c_scene_playing(w) ? FM1_LED_LIT : c_scene_has(w) ? FM1_LED_DIM : FM1_LED_OFF;     /* (every lane owner's: V3, 331) */
        } else if (b11 && lo_kit(lo)) {                /* B11 held on a kit: the pads; the chosen lit */
            l = (P.t[t].pad_sel & 16) + w == (P.t[t].pad_sel & (FD_NPAD - 1)) ? FM1_LED_LIT : FM1_LED_DIM;
        } else if (F.keys_on && v != FM1_V_BROWSE) {    /* the keys play the scale: the roots mid */
            l = F.key[k] ? FM1_LED_LIT : w % 7 == 0 ? FM1_LED_MID : FM1_LED_DIM;
        } else if (v != FM1_V_BROWSE) {
            const int s = C.spage[lo] * 16 + w;
            int locked = 0;
            for (int i = 0; i < c->nl; i++)
                locked |= c->l[i].step == s;
            if (F.key[k])
                l = FM1_LED_LIT;
            else if (c_step_on(lo, c, s))
                l = locked ? FM1_LED_MID : FM1_LED_LIT;      /* a trig with locks dimmer (decision 8) */
            else if (s == q_step(lo))
                l = FM1_LED_DIM;
        }
        lv[id] = l;
    }
}
