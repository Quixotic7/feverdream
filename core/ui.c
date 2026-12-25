/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* The screen (docs/DESIGN.md 3.1, docs/ARCHITECTURE.md 7): drawn from scratch every frame from the focus record
 * and the model. Pictures at rest, words on touch; one thing, full screen; three sizes of type and no fourth
 * line. Every view here has its words in ui_words: nothing is shown that cannot be said. */
#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "verb.h"
#include "ctl.h"
#include "multi.h"
#include "tone.h"
#include "elasti.h"
#include "strum.h"
#include "evil.h"
#include "brackish.h"
#include "brackish_pic.h"
#include "badrec.h"
#include "badrec_pic.h"

#define XL(s, x, y, t) g_text(s, x, y, t, 1, 4)
#define LG(s, x, y, t) g_text(s, x, y, t, 1, 2)
#define SM(s, x, y, t) g_text(s, x, y, t, 1, 1)

static void poly(gfx *s, const int *p, int n)
{
    int i;
    for (i = 0; i + 1 < n; i++)
        g_line(s, p[i * 2], p[i * 2 + 1], p[i * 2 + 2], p[i * 2 + 3], 1);
}

/* ------------------------------------------------------------------ the parts of a rest view */
static void step_text(const fd_clip *c, int st, char *notes, int ncap);

static int held_step(void)                              /* the first step held past the hold time, on this page; or -1 */
{
    int i;
    for (i = 0; i < 16; i++)
        if (C.step[i].down && C.step[i].held)
            return i;
    return -1;
}

/* the 16 steps of the page shown: solid a note, with the page's signs (docs/mockups/lanes-move): dithered a chance,
 * sliced a ratchet, notched a condition; a triangle a lock with no note, a tick over a note with locks; a line under
 * each beat; the playhead's cell inverted */
static void steps_row_at(gfx *s, int y, int ph)
{
    const int t = c_lo(), page = C.spage[t];             /* (the lane owner's: a strip's on its Loop screen, 255) */
    const fd_clip *c = c_clip();
    const int a = m_clip_start(c);
    int i;
    for (i = 0; i < 16; i++) {
        const int st = page * 16 + i, x = i * 8;
        fd_trig tg;
        const fd_trig *g = t < FD_NT ? m_trig_eff(&P.t[t], c, st, &tg) : &c->t[st];      /* (a kit under LANES: the chosen pad's; a strip's its own) */
        const int on = c_step_on(t, c, st), locks = m_step_locks(c, st);
        if (i % 4 == 0)
            g_hl(s, x + 1, y + 9, 5, 1);
        if (c_step_dead(t, c, st))
            continue;
        if (!on && !locks && g->func == FN_NONE) {
            if (st >= a && st < a + c->len)
                g_set(s, x + 3, y + 4, 1);
        } else if (!on) {
            g_line(s, x + 1, y + 6, x + 3, y + 2, 1);
            g_line(s, x + 3, y + 2, x + 5, y + 6, 1);
            g_hl(s, x + 1, y + 6, 5, 1);
        } else {
            int j, k;
            g_fill(s, x + 1, y + 2, 5, 5, 1);           /* the page's three signs, together when a step has more than one */
            if (g->ratch == 2)                          /* a RATCHET of two: two slices */
                g_vl(s, x + 3, y + 2, 5, 0);
            else if (g->ratch >= 3) {                   /* three and more: three slices */
                g_vl(s, x + 2, y + 2, 5, 0);
                g_vl(s, x + 4, y + 2, 5, 0);
            }
            if (g->chance < 100)                        /* a CHANCE under 100: dithered */
                for (j = 0; j < 5; j++)
                    for (k = 0; k < 5; k++)
                        if ((k + j) & 1)
                            g_set(s, x + 1 + k, y + 2 + j, 0);
            if (g->cond)                                /* a CONDITION: a notch from the upper right corner */
                g_fill(s, x + 4, y + 2, 2, 2, 0);
            if (locks)
                g_hl(s, x + 2, y, 3, 1);
            if (g->flags & TF_MUTE)
                g_line(s, x, y + 7, x + 6, y + 1, 1);
        }
        if (st == ph)
            g_inv(s, x, y + 1, 7, 7);
        if (C.step[i].down && C.step[i].held && !c_loop_mode())
            g_rect(s, x - 1, y - 1, 9, 10, 1);
        if (C.cb_clip == t * FD_NC + c_lo_sel(t) && (C.cb_mark[st / 32] >> (st % 32)) & 1u)
            g_dots(s, x, y + 8, 7, 2);
    }
}

static void steps_row(gfx *s, int y) { steps_row_at(s, y, q_step(c_lo())); }

static void hs_line(const hs_chord *c, int f, char *o, int cap);
/* a HARMONOSCOPE knob's card (docs/HARMONOSCOPE.md): FORMAT, the chord written as that value writes it; HISTORY, the
 * chord that far back, twice the size. Both with its notes on one octave of keys. num: -n for HISTORY */
static void hs_card(gfx *s, const fd_target *g, float raw, char *num, int cap)
{
    hs_chord c;
    uint8_t p[8];
    int n, i, x, w = 0, pcs = 0;
    char ln[96];
    const int sl = DV_MFX_SLOT(g->dv), back = (int)lroundf(raw);
    if (g->p->id == 3) {
        float *pv = P.t[g->track].mfxp[sl], was = pv[3];
        snprintf(num, (size_t)cap, back ? "-%d" : "NOW", back);
        pv[3] = (float)back;                            /* (the chord that far back, as the knob has it now) */
        n = c_hs_chord(g->track, sl, &c, p, &w);
        pv[3] = was;
    } else
        n = c_hs_chord(g->track, sl, &c, p, &w);
    if (!n) {
        g_text(s, 4, 26, "NO CHORD", 1, 1);
        return;
    }
    if (g->p->id == 3) {
        const int k = (int)strlen(c.shortn) * 12 - 2 <= 60 ? 2 : 1;
        g_texta(s, 4, 14, c.shortn, 1, k);
    } else {
        hs_line(&c, back % 5, ln, sizeof ln);
        if ((int)strlen(ln) > 10)
            ln[10] = 0;
        g_texta(s, 4, 18, ln, 1, 1);
    }
    for (i = 0; i < c.n; i++)
        pcs |= 1 << c.pc[i];
    for (i = 0, x = 0; i < 12; i++)                     /* one octave of keys: a lit white key filled, a lit black one hollow */
        if (!((0x54a >> i) & 1)) {
            if (pcs >> i & 1) g_fill(s, 4 + x * 8, 36, 7, 16, 1); else g_rect(s, 4 + x * 8, 36, 7, 16, 1);
            x++;
        }
    for (i = 0, x = 0; i < 12; i++) {
        if (!((0x54a >> i) & 1)) { x++; continue; }
        g_fill(s, 4 + x * 8 - 4, 36, 7, 10, 0);
        if (pcs >> i & 1) g_rect(s, 4 + x * 8 - 3, 36, 5, 9, 1); else g_fill(s, 4 + x * 8 - 3, 36, 5, 9, 1);
    }
}
static void corner(gfx *s)
{
    const int x = 117, y = 33;
    const int trig = C.trig_view && !c_nb();            /* (BEND says its name itself: 809) */
    if (Q.rec || Q.fill || trig || C.shift_latch || (C.shift.down && C.shift.held) || (C.toggle.down && C.toggle.held)
        || C.loop_latch)
        g_fill(s, x - 2, y - 2, 13, 15, 0);             /* a notch, so it reads over the boxes */
    if (Q.rec)
        g_disc(s, x + 5, y + 5, 4, 1);
    else if (Q.fill) {
        g_rect(s, x, y, 11, 9, 1);
        g_dith(s, x, y, 11, 9);
    } else if (trig) {
        g_rect(s, x, y, 11, 11, 1);
        g_text(s, x + 3, y + 2, "T", 1, 1);
    } else if (C.shift_latch || (C.shift.down && C.shift.held) || (C.toggle.down && C.toggle.held)) {
        g_fill(s, x, y, 11, 11, 1);
        g_text(s, x + 3, y + 2, "S", 0, 1);
    } else if (C.loop_latch) {
        g_rect(s, x, y + 2, 11, 7, 1);
        g_line(s, x + 7, y, x + 9, y + 2, 1);
        g_line(s, x + 9, y + 2, x + 7, y + 4, 1);
    }
}

/* ------------------------------------------------------------------ the icons (core/icons.c) */
static float anim_ph(void) { return (float)(C.now % 2000u) / 2000.0f; }   /* the time things move by themselves */

static float picto_live(const fd_target *g, int i, float v)   /* as the sound is using it, on any device (7.2); still under the hand */
{
    return !c_held_steps(0) && !(C.pop == POP_ENC && C.pop_enc == i) ? par_norm(g->p, c_target_live(g)) : v;
}

/* An envelope's icon shows all four parts. The knob's own part is its value; the other three are read here from the
 * same device: the values whose pictures are the same envelope's (the filter's four, or the amplifier's four) */
static void env_said(const fd_target *g)
{
    const int base = g->p->picto >= PIC_FA && g->p->picto <= PIC_FR ? PIC_FA : g->p->picto >= PIC_AA && g->p->picto <= PIC_AR ? PIC_AA : -1;
    int i;
    fd_icon_env(-1, 0);
    if (base < 0)
        return;
    for (i = 0; i < g->d->npar; i++) {
        const fd_param *q = &g->d->par[i];
        if (q->picto >= base && q->picto < base + 4 && q != g->p) {
            fd_target o = *g;
            o.p = q;
            fd_icon_env(q->picto - base, par_norm(q, c_target_get(&o)));
        }
    }
}

/* the page's eight icons, two rows of four as the knobs lie, each 30 wide and rh high, the first row at y0 */
static void icons8(gfx *s, int y0, int rh)
{
    const float ph = anim_ph();
    int i;
    for (i = 0; i < 8; i++) {
        fd_target g;
        float raw, v;
        if (!c_target(i, &g))
            continue;
        raw = c_target_get(&g);
        v = par_norm(g.p, raw);
        env_said(&g);
        fd_icon(s, g.p->picto, (i % 4) * 32 + 1, y0 + (i / 4) * (rh + 2), 30, rh, picto_live(&g, i, v), raw, ph,
                g.track);
        fd_icon_env(-1, 0);
    }
}

/* a name in the name slot: 2x, at most 10 characters; a longer one is cut, never shrunk (Screen system 2) */
static void page_name(gfx *s, const char *text, int y)
{
    char b[11];
    snprintf(b, sizeof b, "%.10s", text);
    g_text(s, 1, y, b, 1, 2);
}
/* a page's name. A kit pad's own page says which pad it is, since its eight knobs are that pad's and no other's */
static const char *page_title(int t, const fd_dev *d, int pg)
{
    static char b[8] = "PAD ";
    const int n = (P.t[t].pad_sel & (FD_NPAD - 1)) + 1;
    if (pg < 0)
        return d->name;
    if (!c_pad_page(t))
        return d->page[pg].name;
    b[4] = (char)('0' + (n > 9 ? n / 10 : n)), b[5] = n > 9 ? (char)('0' + n % 10) : 0, b[6] = 0;      /* (a pad of the second bank past 19 was written with a sign for its second figure) */
    return b;
}

/* ------------------------------------------------------------------ device icons, 18 x 18, for the belt */
static void ic_pads(gfx *s, int x, int y)
{
    int r, c;
    for (r = 0; r < 3; r++)
        for (c = 0; c < 3; c++) {
            if ((r == 2 && c == 0) || (r == 1 && c == 2)) g_fill(s, x + 2 + c * 5, y + 2 + r * 5, 4, 4, 1);
            else g_rect(s, x + 2 + c * 5, y + 2 + r * 5, 4, 4, 1);
        }
}

/* MACROS: eight bars in two rows of four. Chosen, it is drawn finer than an icon doubled (docs/mockups/move-screen 15) */
static void ic_macs(gfx *s, int x, int y)
{
    static const uint8_t F[8] = { 4, 2, 5, 1, 1, 5, 2, 4 };
    int i;
    for (i = 0; i < 8; i++) {
        const int bx = x + (i & 3) * 5, by = y + (i >> 2) * 10;
        g_rect(s, bx, by, 3, 8, 1);
        g_fill(s, bx, by + 7 - F[i], 3, F[i] + 1, 1);
    }
}
static void ic_seq(gfx *s, int x, int y)
{
    int r, c;
    for (r = 0; r < 2; r++)
        for (c = 0; c < 4; c++) {
            if ((r == 0 && (c == 0 || c == 2)) || (r == 1 && (c == 1 || c == 2))) g_fill(s, x + 1 + c * 4, y + 4 + r * 6, 3, 4, 1);
            else g_rect(s, x + 1 + c * 4, y + 4 + r * 6, 3, 4, 1);
        }
}

static void ic_synth(gfx *s, int x, int y)
{
    const int p[] = { x + 1, y + 13, x + 7, y + 4, x + 7, y + 13, x + 13, y + 4, x + 13, y + 13, x + 16, y + 9 };
    poly(s, p, 6);
    g_dots(s, x + 1, y + 15, 16, 2);
}

static void ic_sampler(gfx *s, int x, int y)
{
    static const int8_t H[8] = { 2, 6, 4, 7, 3, 5, 2, 1 };
    int i;
    for (i = 0; i < 8; i++)
        g_vl(s, x + 1 + i * 2, y + 9 - H[i], H[i] * 2, 1);
    g_dots(s, x + 1, y + 16, 16, 2);
}

static void ic_kit(gfx *s, int x, int y)
{
    g_circ(s, x + 8, y + 7, 6, 1);
    g_circ(s, x + 8, y + 7, 3, 1);
    g_line(s, x + 12, y + 14, x + 16, y + 17, 1);
    g_line(s, x + 4, y + 14, x, y + 17, 1);
}

static void ic_mix(gfx *s, int x, int y)
{
    static const int8_t K[3] = { 9, 4, 11 };
    int i;
    for (i = 0; i < 3; i++) {
        g_vl(s, x + 3 + i * 6, y + 2, 14, 1);
        g_fill(s, x + 1 + i * 6, y + K[i], 5, 3, 1);
    }
}

static void ic_pan(gfx *s, int x, int y)
{
    g_circ(s, x + 8, y + 8, 7, 1);
    g_line(s, x + 8, y + 8, x + 12, y + 3, 1);
}

static void ic_level(gfx *s, int x, int y)
{
    static const int8_t H[4] = { 6, 12, 9, 14 };
    int i;
    for (i = 0; i < 4; i++)
        g_fill(s, x + 1 + i * 4, y + 16 - H[i], 3, H[i], 1);
}

static void ic_clip(gfx *s, int x, int y)               /* the clips: a grid, one playing */
{
    int r, c;
    for (r = 0; r < 4; r++)
        for (c = 0; c < 4; c++) {
            if (r == 1 && c == 2) g_fill(s, x + 1 + c * 4, y + 1 + r * 4, 3, 3, 1);
            else g_set(s, x + 2 + c * 4, y + 2 + r * 4, 1);
        }
}

static void ic_track(gfx *s, int x, int y)              /* one track's strip: a fader and a knob */
{
    g_vl(s, x + 4, y + 1, 16, 1);
    g_fill(s, x + 2, y + 9, 5, 3, 1);
    g_circ(s, x + 12, y + 5, 3, 1);
    g_vl(s, x + 12, y + 11, 6, 1);
}

static void ic_send(gfx *s, int x, int y, int n)        /* a send: an arrow out, and its number in dots */
{
    int i;
    g_hl(s, x + 1, y + 6, 13, 1);
    g_line(s, x + 10, y + 3, x + 14, y + 6, 1);
    g_line(s, x + 10, y + 9, x + 14, y + 6, 1);
    for (i = 0; i < n; i++)
        g_fill(s, x + 2 + i * 5, y + 13, 3, 3, 1);
}
static void ic_send1(gfx *s, int x, int y) { ic_send(s, x, y, 1); }
static void ic_send2(gfx *s, int x, int y) { ic_send(s, x, y, 2); }
static void ic_master(gfx *s, int x, int y)             /* everything, under its ceiling */
{
    g_hl(s, x, y + 2, 18, 1), g_hl(s, x, y + 3, 18, 1);
    g_fill(s, x + 1, y + 8, 4, 9, 1), g_fill(s, x + 7, y + 5, 4, 12, 1), g_fill(s, x + 13, y + 10, 4, 7, 1);
}

/* the effects' boxes: each is what the effect does to a wave, or to a level */
static void ic_add(gfx *s, int x, int y)                /* the +: one more can go here */
{
    g_fill(s, x + 7, y + 2, 4, 14, 1);
    g_fill(s, x + 2, y + 7, 14, 4, 1);
}
static void ic_drive(gfx *s, int x, int y)              /* a wave with its tops flattened */
{
    const int p[] = { x, y + 9, x + 2, y + 3, x + 7, y + 3, x + 9, y + 9, x + 11, y + 15, x + 15, y + 15, x + 17, y + 9 };
    poly(s, p, 7);
    g_hl(s, x + 2, y + 4, 6, 1), g_hl(s, x + 11, y + 14, 5, 1);
}
static void ic_crush(gfx *s, int x, int y)              /* a slope made of steps */
{
    const int p[] = { x, y + 15, x + 4, y + 15, x + 4, y + 11, x + 8, y + 11, x + 8, y + 7, x + 12, y + 7, x + 12, y + 3, x + 17, y + 3 };
    poly(s, p, 8);
}
static void ic_filter(gfx *s, int x, int y)             /* what is let through: level, then a hump, then the fall */
{
    const int p[] = { x, y + 8, x + 8, y + 8, x + 11, y + 4, x + 13, y + 8, x + 17, y + 16 };
    poly(s, p, 5);
    g_dots(s, x, y + 16, 12, 2);
}
static void ic_comp(gfx *s, int x, int y)               /* what comes out for what goes in: bent over at the threshold */
{
    const int p[] = { x + 1, y + 16, x + 9, y + 8, x + 17, y + 5 };
    poly(s, p, 3);
    g_vl(s, x + 1, y + 1, 16, 1), g_hl(s, x + 1, y + 16, 16, 1);
    g_dots(s, x + 9, y + 9, 2, 1);
}
static void ic_eq(gfx *s, int x, int y)                 /* three bands, up and down from the middle */
{
    g_hl(s, x, y + 9, 18, 1);
    g_fill(s, x + 2, y + 4, 3, 5, 1), g_fill(s, x + 8, y + 10, 3, 5, 1), g_fill(s, x + 13, y + 2, 3, 7, 1);
}
static void ic_trem(gfx *s, int x, int y)               /* a level that rises and falls */
{
    static const int8_t H[9] = { 2, 5, 8, 5, 2, 5, 8, 5, 2 };
    int i;
    for (i = 0; i < 9; i++)
        g_vl(s, x + 1 + i * 2, y + 9 - H[i], H[i] * 2, 1);
}
static void ic_chorus(gfx *s, int x, int y)             /* two waves a little apart */
{
    const int a[] = { x, y + 8, x + 4, y + 3, x + 9, y + 8, x + 13, y + 3, x + 17, y + 8 };
    const int b[] = { x, y + 14, x + 4, y + 9, x + 9, y + 14, x + 13, y + 9, x + 17, y + 14 };
    poly(s, a, 5), poly(s, b, 5);
}
static void ic_gate(gfx *s, int x, int y)               /* open, shut, open, shut */
{
    const int p[] = { x, y + 15, x + 2, y + 15, x + 2, y + 3, x + 7, y + 3, x + 7, y + 15, x + 11, y + 15, x + 11, y + 3, x + 16, y + 3, x + 16, y + 15, x + 17, y + 15 };
    poly(s, p, 10);
}
static void ic_delay(gfx *s, int x, int y)              /* a sound and its echoes, each smaller */
{
    g_fill(s, x + 1, y + 2, 3, 14, 1), g_fill(s, x + 6, y + 7, 3, 9, 1), g_fill(s, x + 11, y + 11, 3, 5, 1), g_fill(s, x + 15, y + 14, 2, 2, 1);
}
static void ic_reverb(gfx *s, int x, int y)             /* a sound and the room dying away after it */
{
    int i;
    g_fill(s, x + 1, y + 2, 2, 14, 1);
    g_line(s, x + 3, y + 3, x + 17, y + 15, 1);
    for (i = 0; i < 6; i++)
        g_vl(s, x + 5 + i * 2, y + 6 + i * 2, 10 - i * 2, 1);
}
static void ic_lofi(gfx *s, int x, int y)               /* steps, with a piece missing */
{
    g_fill(s, x + 1, y + 11, 3, 3, 1), g_fill(s, x + 4, y + 7, 3, 3, 1), g_fill(s, x + 7, y + 3, 3, 3, 1);
    g_fill(s, x + 13, y + 7, 3, 3, 1), g_fill(s, x + 16, y + 11, 2, 3, 1);
    g_dots(s, x + 1, y + 16, 16, 2);
}
/* Elasticat's effect machines (elasti_fx.c): the five it shares a name with take the engine's own pictures */
static void ic_destroy(gfx *s, int x, int y)            /* a wave broken into teeth */
{
    const int p[] = { x + 1, y + 13, x + 4, y + 3, x + 6, y + 12, x + 9, y + 2, x + 11, y + 15, x + 14, y + 5, x + 17, y + 13 };
    poly(s, p, 7);
}
static void ic_echo(gfx *s, int x, int y)               /* echoes on two sides, the lower ones later */
{
    g_fill(s, x + 1, y + 1, 2, 7, 1), g_fill(s, x + 7, y + 4, 2, 4, 1), g_fill(s, x + 13, y + 6, 2, 2, 1);
    g_fill(s, x + 4, y + 10, 2, 7, 1), g_fill(s, x + 10, y + 13, 2, 4, 1), g_fill(s, x + 16, y + 15, 2, 2, 1);
}
static void ic_bhole(gfx *s, int x, int y)              /* a ring, and what falls into it */
{
    g_circ(s, x + 9, y + 9, 8, 1), g_disc(s, x + 9, y + 9, 3, 1);
    g_dots(s, x + 3, y + 9, 4, 2), g_dots(s, x + 13, y + 9, 4, 2);
}
static void ic_flanger(gfx *s, int x, int y)            /* a comb: teeth close together */
{
    int i;
    g_hl(s, x + 1, y + 3, 16, 1);
    for (i = 0; i < 5; i++)
        g_vl(s, x + 2 + i * 3 + (i > 2), y + 3, 13 - i * 2, 1);
}
static void ic_phaser(gfx *s, int x, int y)             /* a level with two notches cut in it */
{
    const int p[] = { x + 1, y + 4, x + 4, y + 4, x + 6, y + 15, x + 8, y + 4, x + 11, y + 4, x + 13, y + 15, x + 15, y + 4, x + 17, y + 4 };
    poly(s, p, 8);
}
static void ic_djeq(gfx *s, int x, int y)               /* three bands: one up, one killed, one down */
{
    g_hl(s, x + 1, y + 9, 16, 1);
    g_fill(s, x + 2, y + 3, 4, 6, 1), g_rect(s, x + 7, y + 9, 4, 8, 1), g_fill(s, x + 12, y + 9, 4, 4, 1);
}
static void ic_duck(gfx *s, int x, int y)               /* a level that dips and comes back */
{
    const int p[] = { x + 1, y + 4, x + 5, y + 4, x + 7, y + 14, x + 13, y + 5, x + 17, y + 4 };
    poly(s, p, 5);
    g_dots(s, x + 1, y + 16, 16, 2);
}
static void ic_tape(gfx *s, int x, int y)               /* two reels and the tape between them */
{
    g_circ(s, x + 4, y + 7, 4, 1), g_circ(s, x + 13, y + 7, 4, 1), g_set(s, x + 4, y + 7, 1), g_set(s, x + 13, y + 7, 1);
    g_hl(s, x + 4, y + 12, 10, 1);
    g_fill(s, x + 2, y + 15, 2, 2, 1), g_fill(s, x + 7, y + 16, 2, 1, 1), g_set(s, x + 12, y + 16, 1);
}
static void ic_cass(gfx *s, int x, int y)               /* a cassette: its shell, its two hubs */
{
    g_rect(s, x + 1, y + 3, 16, 12, 1);
    g_circ(s, x + 6, y + 8, 2, 1), g_circ(s, x + 12, y + 8, 2, 1);
    g_hl(s, x + 5, y + 13, 8, 1);
}
static void ic_motion(gfx *s, int x, int y)             /* a thing going from side to side */
{
    g_disc(s, x + 9, y + 9, 3, 1);
    g_line(s, x + 1, y + 9, x + 4, y + 6, 1), g_line(s, x + 1, y + 9, x + 4, y + 12, 1);
    g_line(s, x + 17, y + 9, x + 14, y + 6, 1), g_line(s, x + 17, y + 9, x + 14, y + 12, 1);
}
static void ic_rings(gfx *s, int x, int y)              /* one wave times another: a ring with a cross in it */
{
    g_circ(s, x + 9, y + 9, 7, 1);
    g_line(s, x + 5, y + 5, x + 13, y + 13, 1), g_line(s, x + 13, y + 5, x + 5, y + 13, 1);
}
static void ic_limit(gfx *s, int x, int y)              /* a wave whose top is cut off at a line */
{
    const int p[] = { x + 1, y + 14, x + 5, y + 5, x + 12, y + 5, x + 17, y + 14 };
    poly(s, p, 4);
    g_dots(s, x + 1, y + 3, 16, 2);
}
static void ic_lgate(gfx *s, int x, int y)              /* GATE: the sound's level, bar by bar, a dotted line across; over it the bars pass (filled), under it they are shut (outlined) */
{
    static const int H[5] = { 13, 11, 4, 3, 12 };
    int i;
    for (i = 0; i < 5; i++) {
        if (H[i] > 7) g_fill(s, x + 1 + i * 4, y + 17 - H[i], 3, H[i], 1);
        else g_rect(s, x + 1 + i * 4, y + 17 - H[i], 3, H[i], 1);
    }
    g_dots(s, x, y + 9, 19, 2);
}
static void ic_stutter(gfx *s, int x, int y)            /* STUTTER: a slice caught, outlined, and its repeats after it, each fainter and smaller */
{
    g_rect(s, x, y + 4, 5, 12, 1), g_fill(s, x + 1, y + 6, 3, 9, 1);
    g_fill(s, x + 7, y + 8, 3, 7, 1), g_fill(s, x + 11, y + 10, 3, 5, 1), g_fill(s, x + 15, y + 12, 3, 3, 1);
}
static void ic_reson(gfx *s, int x, int y)              /* RESONATOR: a hit, and the note it rings on after it, dying away */
{
    int i;
    g_vl(s, x + 1, y + 1, 16, 1);
    for (i = 0; i < 4; i++) {
        const int a = 7 - i * 2;
        g_line(s, x + 3 + i * 4, y + 9 - a, x + 5 + i * 4, y + 9 + a, 1), g_line(s, x + 5 + i * 4, y + 9 + a, x + 7 + i * 4, y + 9 - (a > 1 ? a - 1 : 1), 1);
    }
}
static void ic_pshift(gfx *s, int x, int y)             /* PITCH: a slow wave, and above it a faster one, an arrow up between */
{
    const int lo[] = { x, y + 15, x + 4, y + 11, x + 8, y + 15, x + 12, y + 11, x + 16, y + 15 };
    const int hi[] = { x + 6, y + 6, x + 8, y + 3, x + 10, y + 6, x + 12, y + 3, x + 14, y + 6, x + 16, y + 3, x + 18, y + 6 };
    poly(s, lo, 5), poly(s, hi, 7);
    g_vl(s, x + 2, y + 2, 7, 1), g_line(s, x, y + 4, x + 2, y + 2, 1), g_line(s, x + 4, y + 4, x + 2, y + 2, 1);
}
static void ic_plug(gfx *s, int x, int y)               /* a device made outside the engine: a plug */
{
    g_rect(s, x + 5, y + 6, 8, 8, 1);
    g_vl(s, x + 7, y + 2, 4, 1), g_vl(s, x + 10, y + 2, 4, 1), g_vl(s, x + 8, y + 14, 3, 1), g_vl(s, x + 9, y + 14, 3, 1);
}

/* the other two sequencers' boxes, and the tools' */
static void ic_lanes(gfx *s, int x, int y)              /* rows of steps, each as long as it likes */
{
    static const int8_t LEN[4] = { 16, 9, 13, 6 };
    int r, c;
    for (r = 0; r < 4; r++)
        for (c = 0; c * 4 < LEN[r]; c++)
            g_fill(s, x + 1 + c * 4, y + 1 + r * 4, 3, 3, 1);
}
static void ic_tumble(gfx *s, int x, int y)             /* a five-sided thing with notes loose in it */
{
    const int p[] = { x + 9, y, x + 17, y + 6, x + 14, y + 16, x + 4, y + 16, x + 1, y + 6, x + 9, y };
    poly(s, p, 6);
    g_fill(s, x + 7, y + 6, 2, 2, 1), g_fill(s, x + 11, y + 10, 2, 2, 1), g_fill(s, x + 6, y + 12, 2, 2, 1);
}

/* the MIDI effects' boxes (docs/DEVICES-PLAN.md 2): each is what it does to a note */
static void head(gfx *s, int x, int y)                  /* a note's head, 5 x 3, a stem going up from its right */
{
    g_fill(s, x + 1, y, 4, 3, 1), g_vl(s, x, y + 1, 1, 1), g_vl(s, x + 4, y - 7, 7, 1);
}
static void ic_monitor(gfx *s, int x, int y)            /* a screen with a note on it */
{
    g_rect(s, x + 1, y + 1, 16, 13, 1);
    head(s, x + 6, y + 9);
    g_hl(s, x + 5, y + 16, 8, 1);
}
static void ic_transpose(gfx *s, int x, int y)          /* a note, and an arrow up from it */
{
    head(s, x + 1, y + 13);
    g_vl(s, x + 13, y + 3, 13, 1);
    g_line(s, x + 9, y + 7, x + 13, y + 3, 1), g_line(s, x + 17, y + 7, x + 13, y + 3, 1);
}
static void ic_scale(gfx *s, int x, int y)              /* steps going up, one left out */
{
    int i;
    for (i = 0; i < 5; i++) {
        if (i == 2) g_rect(s, x + i * 4, y + 14 - i * 3, 3, 3, 1);
        else g_fill(s, x + i * 4, y + 14 - i * 3, 3, 3, 1);
    }
}
static void ic_chancez(gfx *s, int x, int y)            /* a die */
{
    g_rect(s, x + 1, y + 1, 16, 16, 1);
    g_fill(s, x + 4, y + 4, 3, 3, 1), g_fill(s, x + 8, y + 8, 3, 3, 1), g_fill(s, x + 12, y + 12, 3, 3, 1);
}
static void ic_mono(gfx *s, int x, int y)               /* two notes, the first cut short by the second */
{
    g_fill(s, x, y + 4, 9, 4, 1), g_rect(s, x + 9, y + 4, 8, 4, 1);
    g_dash(s, x + 9, y + 1, x + 9, y + 17, 1, 1, 1);
    g_fill(s, x + 10, y + 11, 8, 4, 1);
}
static void ic_harm(gfx *s, int x, int y)               /* a chord: three heads on one stem */
{
    head(s, x + 6, y + 14), head(s, x + 6, y + 10), head(s, x + 6, y + 6);
}

static void ic_arp(gfx *s, int x, int y)                /* notes climbing one after another, a path through them */
{
    head(s, x, y + 15), head(s, x + 6, y + 11), head(s, x + 12, y + 7);
    g_dash(s, x + 2, y + 17, x + 14, y + 9, 1, 1, 1);
}
static void ic_repeat(gfx *s, int x, int y)             /* a note, and its strikes after it, each smaller */
{
    head(s, x, y + 13);
    g_fill(s, x + 8, y + 10, 2, 6, 1), g_fill(s, x + 12, y + 12, 2, 4, 1), g_fill(s, x + 16, y + 14, 2, 2, 1);
}
static void ic_chordz(gfx *s, int x, int y)             /* one key goes in, three keys light */
{
    int i;
    for (i = 0; i < 6; i++) {
        if (i == 0 || i == 2 || i == 4) g_fill(s, x + i * 3, y + 6, 3, 12, 1);
        else g_rect(s, x + i * 3, y + 6, 3, 12, 1);
    }
    g_vl(s, x + 1, y, 4, 1);
}
static void ic_hscope(gfx *s, int x, int y)             /* HARMONOSCOPE: a lens over a chord's three notes */
{
    g_circ(s, x + 7, y + 7, 7, 1);
    g_fill(s, x + 4, y + 9, 3, 2, 1), g_fill(s, x + 7, y + 6, 3, 2, 1), g_fill(s, x + 10, y + 3, 3, 2, 1);
    g_line(s, x + 12, y + 12, x + 17, y + 17, 1), g_line(s, x + 13, y + 12, x + 18, y + 17, 1);
}
static void ic_rnote(gfx *s, int x, int y)              /* a note, and a cloud of notes it might be */
{
    head(s, x, y + 13);
    g_fill(s, x + 10, y + 2, 2, 2, 1), g_fill(s, x + 15, y + 5, 2, 2, 1), g_fill(s, x + 11, y + 9, 2, 2, 1),
        g_fill(s, x + 16, y + 12, 2, 2, 1), g_fill(s, x + 12, y + 15, 2, 2, 1);
}
static void ic_select(gfx *s, int x, int y)             /* three lanes, one taken */
{
    g_rect(s, x, y + 1, 18, 4, 1), g_fill(s, x, y + 7, 18, 4, 1), g_rect(s, x, y + 13, 18, 4, 1);
}
static void ic_croot(gfx *s, int x, int y)              /* a root, and the chord stacked on it */
{
    head(s, x, y + 15);
    g_fill(s, x + 8, y + 12, 4, 3, 1), g_fill(s, x + 8, y + 7, 4, 3, 1), g_fill(s, x + 8, y + 2, 4, 3, 1);
    g_vl(s, x + 13, y + 2, 13, 1);
}
static void ic_rake(gfx *s, int x, int y)               /* a ring of notes, and the pick going round it */
{
    int i;
    for (i = 0; i < 8; i++) {
        const float a = 6.2831853f * (float)i / 8.0f;
        g_fill(s, x + 8 + (int)lroundf(7.0f * cosf(a)), y + 8 + (int)lroundf(7.0f * sinf(a)), 2, 2, 1);
    }
    g_line(s, x + 9, y + 9, x + 14, y + 4, 1);
}
static void ic_griii(gfx *s, int x, int y)              /* four rows of steps, each hit in its own spread */
{
    static const uint8_t R[4] = { 0x11, 0x44, 0xaa, 0x24 };
    int r, c;
    for (r = 0; r < 4; r++)
        for (c = 0; c < 8; c++)
            if (R[r] >> c & 1) g_fill(s, x + c * 2 + 1, y + 1 + r * 4, 2, 3, 1);
            else g_hl(s, x + c * 2 + 1, y + 3 + r * 4, 1, 1);
}

static void ic_lfo(gfx *s, int x, int y)                /* a wave, once round */
{
    int i, py = -1;
    for (i = 0; i < 18; i++) {
        const int yy = y + 9 - (int)lroundf(7.0f * sinf(6.2831853f * (float)i / 17.0f));
        if (py >= 0) g_line(s, x + i - 1, py, x + i, yy, 1);
        py = yy;
    }
}
static void ic_mrand(gfx *s, int x, int y)              /* a line that steps where chance puts it */
{
    static const int H[6] = { 10, 3, 13, 6, 15, 8 };
    int i;
    for (i = 0; i < 6; i++) {
        g_hl(s, x + i * 3, y + H[i], 3, 1);
        if (i) g_vl(s, x + i * 3, H[i] < H[i - 1] ? y + H[i] : y + H[i - 1], abs(H[i] - H[i - 1]) + 1, 1);
    }
}
static void ic_menv(gfx *s, int x, int y)               /* up, down to a level, held, and away */
{
    g_line(s, x, y + 16, x + 4, y + 1, 1), g_line(s, x + 4, y + 1, x + 8, y + 8, 1);
    g_hl(s, x + 8, y + 8, 5, 1), g_line(s, x + 12, y + 8, x + 17, y + 16, 1);
}

typedef void (*icon_fn)(gfx *, int, int);
static icon_fn mod_icon(int kind) { return kind == MO_RANDOM ? ic_mrand : kind == MO_ENV ? ic_menv : ic_lfo; }

static icon_fn mfx_icon(int kind)
{
    static const icon_fn MZ[MZ_N] = { ic_plug, ic_monitor, ic_transpose, ic_scale, ic_chancez, ic_mono, ic_harm, ic_arp, ic_repeat, ic_chordz, ic_rnote, ic_select, ic_croot, ic_rake, ic_griii, ic_hscope };
    return kind > MZ_NONE && kind < MZ_N && MZ[kind] ? MZ[kind] : ic_plug;      /* (a kind with no icon yet: the plug, never nothing) */
}

static icon_fn fx_icon(int kind)                        /* a kind of effect's picture; a plug for one made outside the engine */
{
    static const icon_fn FX[IN_N] = { ic_plug, ic_drive, ic_crush, ic_filter, ic_comp, ic_eq, ic_trem, ic_chorus, ic_gate, ic_delay, ic_reverb, ic_lofi,
        ic_delay, ic_reverb, ic_lofi, ic_comp, ic_destroy, ic_echo, ic_bhole, ic_chorus, ic_flanger, ic_phaser, ic_djeq, ic_duck, ic_tape, ic_cass, ic_motion, ic_rings, ic_limit,
        [IN_LGATE] = ic_lgate, [IN_STUTTER] = ic_stutter, [IN_RESON] = ic_reson, [IN_PITCH] = ic_pshift };
    return kind >= 0 && kind < IN_N && FX[kind] ? FX[kind] : ic_plug;
}
static icon_fn chain_icon(int t, int dv)
{
    const int slot = DV_INS_SLOT(dv);
    if (slot >= 0)
        return fx_icon(P.t[t].ins[slot]);
    if (DV_MFX_SLOT(dv) >= 0)
        return mfx_icon(P.t[t].mfx[DV_MFX_SLOT(dv)]);
    if (DV_MOD_SLOT(dv) >= 0)
        return mod_icon(P.t[t].mod[DV_MOD_SLOT(dv)]);
    switch (dv) {
    case DV_PADS: return ic_pads;
    case DV_SEQ: return c_tumbling(t) ? ic_tumble : P.t[t].seq == SQ_LANES && P.t[t].type == TY_KIT ? ic_lanes : ic_seq;
    case DV_SOUND: return P.t[t].type == TY_EMPTY ? ic_add : P.t[t].type == TY_SYNTH ? ic_synth : P.t[t].type == TY_KIT ? ic_kit : ic_sampler;
    case DV_MACS: return ic_macs;
    case DV_ADD: case DV_MADD: case DV_MODADD: return ic_add;
    default: return ic_mix;
    }
}

static void big(gfx *s, icon_fn fn, int x, int y)       /* an icon at twice its size: the chosen box */
{
    gfx tmp;
    int i, j;
    g_clear(&tmp);
    fn(&tmp, 0, 0);
    for (j = 0; j < 18; j++)
        for (i = 0; i < 18; i++)
            if (tmp.p[j][i])
                g_fill(s, x + 2 * i, y + 2 * j, 2, 2, 1);
}

static void big_macs(gfx *s)
{
    static const uint8_t F[8] = { 10, 6, 12, 4, 3, 13, 7, 9 };      /* (how full each stands: the picture's) */
    int i;
    for (i = 0; i < 8; i++) {
        const int x = 46 + (i & 3) * 10, y = 1 + (i >> 2) * 19;
        g_rect(s, x, y, 7, 17, 1);
        g_fill(s, x, y + 17 - F[i], 7, F[i], 1);
    }
}
/* a picture put out: every other dot of it taken away */
static void unlit(gfx *s, int x, int y, int w, int h)
{
    int i, j;
    for (j = 0; j < h; j++)
        for (i = 0; i < w; i++)
            if ((x + i + y + j) & 1)
                g_set(s, x + i, y + j, 0);
}
/* the belt (3.5): it has the whole screen while the wheel turns; the choice stays in the middle. A box whose device is
 * switched off is a lamp put out (struck: a mark a box, or 0): its picture half its dots, and the chosen one's tile not
 * lit but a dashed frame, with OFF in the corner (the owner, docs/M0-AUDIT.md 91: no line through it) */
static void belt(gfx *s, icon_fn *icons, int n, int sel, float off, const char *name, const uint8_t *struck)
{
    const int o = (int)lroundf(off), moving = o > 1 || o < -1, x1 = GW;
    int i, x;
    for (i = 0; i < n; i++) {
        const int d = i - sel;
        if (!moving && d == 0 && icons[i] == ic_macs) {
            big_macs(s);
            continue;
        }
        if (!moving && d == 0) {
            big(s, icons[i], 46, 1);
            if (struck && struck[i]) {
                unlit(s, 46, 1, 36, 36);
                g_dash(s, 45, 0, 82, 0, 3, 2, 1), g_dash(s, 45, 37, 82, 37, 3, 2, 1);
                g_dash(s, 45, 0, 45, 37, 3, 2, 1), g_dash(s, 82, 0, 82, 37, 3, 2, 1);
                g_text(s, 2, 2, "OFF", 1, 2);
            } else
                g_inv(s, 45, 0, 38, 38);
            continue;
        }
        x = moving ? 55 + d * 22 + o : 55 + d * 22 + (d > 0 ? 10 : -10);
        if (x >= 0 && x + 17 <= x1 - 2) {
            icons[i](s, x, 20);
            if (struck && struck[i])
                unlit(s, x, 20, 18, 18);
        }
    }
    g_hl(s, 0, 38, x1, 1);
    for (x = -6; x < x1; x += 6) {
        const int xx = x + ((-(sel * 22) + o) % 6 + 6) % 6;
        if (xx >= 0 && xx < x1 - 1)
            g_hl(s, xx, 40, 2, 1);
    }
    g_disc(s, 2, 40, 1, 1);
    g_disc(s, x1 - 3, 40, 1, 1);
    g_textc(s, 64, 47, name, 1, 2);
}

/* ------------------------------------------------------------------ the touch views */
static void touch_bar(gfx *s, float v, float live, int enc)
{
    g_dots(s, 2, 57, 124, 2);                           /* at the bottom: the row of eight marks is gone */
    g_vl(s, 2 + (int)(v * 123), 55, 5, 1);
    if (live >= 0)
        g_fill(s, 1 + (int)(live * 123), 56, 3, 3, 1);
    (void)enc;                                          /* no row of eight marks: the hand knows which knob */
}

static void big_value(gfx *s, const char *num, const char *unit, int right)   /* right: where the value ends */
{
    int k = 4;
    while (k > 2 && g_textw(num, k) > (unit[0] ? right - 26 : right - 2))
        k--;
    g_text(s, 2, k == 4 ? 19 : 24, num, 1, k);
    if (unit[0])
        g_text(s, right - g_textw(unit, 1), 40, unit, 1, 1);
}

static const uint16_t PL_MIX[6][7];
#define SP_SAY_STRIP(st) ((st) == 0 ? "Return A" : (st) == 1 ? "Return B" : "Master")
static void draw_macros_of(gfx *s, int t);
static void draw_modz(gfx *s, int t, int slot);
static const uint16_t PL_MAC9[7] = { 0x000, 0x082, 0x0A2, 0x0AA, 0x1AB, 0x1FF, 0x000 };      /* a strip's MACROS: bars of four heights (248) */
static const uint16_t PL_MOD9[7] = { 0x000, 0x060, 0x090, 0x109, 0x006, 0x000, 0x000 };      /* .. a modulator: a wave (248) */
static const uint16_t PL_SEQ9[7] = { 0x000, 0x1B6, 0x1B6, 0x000, 0x0DB, 0x0DB, 0x000 };     /* a strip's SEQ in its chain: two rows of steps, some lit (243) */
static const uint16_t PL_FX[IN_N][7];
/* a meter's lit part: whole for a track that is heard; every other line for one muted or left out by another's solo,
 * which plays on unheard and shows what it would sound (docs/M0-AUDIT.md 135), as the page greys it */
static void dv_grey(gfx *s, int x, int y, int w, int h);
static void meter_fill(gfx *s, int t, int x, int y, int w, int h)
{
    int j;
    if (q_heard(t))
        g_fill(s, x, y, w, h, 1);
    else
        for (j = h - 1; j >= 0; j -= 2)
            g_hl(s, x, y + j, w, 1);
}
static void level_meter(gfx *s, int t, float v)        /* a track's meter, live, with the level's mark across it */
{
    const int x = 116, y = 2, h = 44, lv = (int)(sqrtf(d_meter(t) > 1 ? 1 : d_meter(t)) * (float)(h - 2));
    g_rect(s, x, y, 10, h, 1);
    meter_fill(s, t, x + 2, y + h - 1 - lv, 6, lv);
    g_fill(s, x - 3, y + h - 2 - (int)(v * (float)(h - 3)), 16, 2, 1);
    g_hl(s, x - 2, y + h - 2 - (int)(v * (float)(h - 3)) + 2, 14, 0);
}

static int dv_focus(gfx *s);                            /* a knob touched or turned: the device page's own card (below) */
static int bk_page(gfx *s, int t, int idx);             /* BRACKISH's pages, .. */
static void bk_focus(gfx *s, const fd_target *g, float raw, const char *num, const char *unit);    /* .. a knob of it touched, .. */
static int bk_card(gfx *s);                             /* .. and DICE or NUDGE by hand (below) */
static int rx_page(gfx *s, int t, int idx);             /* BAD RECEPTION's, the same three (808) */
static void rx_focus(gfx *s, const fd_target *g, float raw, const char *num, const char *unit);
static int rx_card(gfx *s);
static int draw_enc(gfx *s) { return c_nb() ? c_nb_card(s) : dv_focus(s); }

/* the page turned while a knob is touched: its header and its name (and the strip, ui_draw), for 0.6 s; then the card again */
static void head_over(gfx *s, int t);
static void lab_fit_to(char *out, int cap, const char *l, int most);
/* SCOPE's first page goes by the kind that is drawn (docs/M0-AUDIT.md 197, 208): its name whole, or 0 on any other page */
static const char *sc_kind_at(int t, int dv, int pg)
{
    const int sl = DV_INS_SLOT(dv);
    const fd_param *k;
    int kd;
    if (sl < 0 || P.t[t].ins[sl] != IN_SCOPE || pg != 0)
        return 0;
    k = dev_param(c_dev_at(t, dv), SC_KIND), kd = (int)lroundf(x_ins_now(t, sl)[SC_KIND]);
    return k && k->choices && kd >= 0 && kd < SC_KINDS ? k->choices[kd] : 0;
}
static const char *sc_kind_name(int t) { return sc_kind_at(t, C.dev[t], C.page[t][C.dev[t]]); }
static void page_flash(gfx *s)
{
    const int t = C.trk;
    const fd_dev *d = c_dev(t);
    const int pg = C.page[t][C.dev[t]];
    const char *kn = sc_kind_name(t);
    char nm[16];
    head_over(s, t);
    if (kn && strlen(kn) > 10)                          /* (a kind too long for the ten letters there is room for: by the labels' rule) */
        lab_fit_to(nm, sizeof nm, kn, 10), kn = nm;
    page_name(s, kn ? kn : page_title(t, d, pg), 20);
}

/* a track chosen: its number in a box the height of the screen, its type, its preset sliding in its slot */
static void track_pop(gfx *s, int t)
{
    static const char *const TY[TY_N] = { "SYNTH", "SAMPLR", "KIT", "AUDIO", "EMPTY" };
    static gfx slot;
    const char *pre = P.t[t].name;
    const int pw = g_textw(pre, 2), over = pw - 82;
    char n[4];
    int i, j, off = 0;
    g_fill(s, 0, 0, 40, 64, 1);
    snprintf(n, sizeof n, "%d", t + 1);
    g_text(s, (40 - g_textw(n, 3)) / 2, 22, n, 0, 3);
    g_text(s, 44, 4, TY[P.t[t].type % TY_N], 1, 2);
    if (over > 0) {                                     /* longer than its slot: it slides, waits, and comes back */
        const uint32_t per = (uint32_t)over * 40u + 1600u, k = C.now % per;
        off = k < 800u ? 0 : k < 800u + (uint32_t)over * 40u ? (int)((k - 800u) / 40u) : over;
    }
    g_clear(&slot);
    g_text(&slot, -off, 0, pre, 1, 2);
    for (j = 0; j < 14; j++)
        for (i = 0; i < 82; i++)
            if (g_get(&slot, i, j))
                g_set(s, 44 + i, 26 + j, 1);
    if (P.t[t].type == TY_SYNTH) {                      /* the type's picture */
        for (i = 0; i < 2; i++) {
            g_line(s, 44 + i * 20, 59, 44 + i * 20 + 19, 47, 1);
            g_vl(s, 44 + i * 20 + 19, 47, 13, 1);
        }
    } else if (P.t[t].type == TY_KIT) {
        for (j = 0; j < 2; j++)
            for (i = 0; i < 5; i++) {
                if ((i + j) % 3 == 0) g_fill(s, 44 + i * 8, 46 + j * 8, 6, 6, 1);
                else g_rect(s, 44 + i * 8, 46 + j * 8, 6, 6, 1);
            }
    } else
        for (i = 0; i < 40; i += 2) {
            const int a = (int)(6 * fabsf(sinf((float)i * 0.4f)) * (1 - (float)i / 50.0f));
            g_vl(s, 44 + i, 53 - a, 2 * a + 1, 1);
        }
}

static void step_text(const fd_clip *c, int st, char *notes, int ncap)
{
    int idx[FD_CHORD], n = m_step_notes(c, st, idx), i, k = 0;
    char nm[16];
    int tank = 0;                                       /* (one of BRACKISH's, of three words: a comma after it) */
    notes[0] = 0;
    for (i = 0; i < n && k < ncap - 6; i++) {
        if (P.t[C.trk].type == TY_KIT) snprintf(nm, sizeof nm, "%.7s", c_pad_name(C.trk, c->n[idx[i]].pitch - 36));     /* (a kit's step by its pad's own name, as the screen has it) */
        else c_note_name(C.trk, c->n[idx[i]].pitch, 1, nm, sizeof nm);
        k += snprintf(notes + k, (size_t)(ncap - k), "%s%s", !i ? "" : tank ? ", " : " ", nm), tank = (c->n[idx[i]].pitch < BK_NOTE_TOP && c_brackish(C.trk)) || c_radio(C.trk);
    }
    if (!n)
        snprintf(notes, (size_t)ncap, "EMPTY");
}

static void step_facts(const fd_clip *c, int st, char *facts, int fcap)   /* what is set on it, for the voice */
{
    const fd_trig *g = &c->t[st];
    char cb[8];
    int k = 0;
    facts[0] = 0;
    if (g->chance < 100) k += snprintf(facts + k, (size_t)(fcap - k), "CHANCE %d ", g->chance);
    if (g->cond && k < fcap - 8) k += snprintf(facts + k, (size_t)(fcap - k), "%s ", fd_cond_name(g->cond, cb));
    if (g->ratch > 1 && k < fcap - 4) k += snprintf(facts + k, (size_t)(fcap - k), "X%d ", g->ratch);
    if (g->func && k < fcap - 10) k += snprintf(facts + k, (size_t)(fcap - k), "%s ", FD_FUNC_NAME[g->func]);
    if ((g->flags & TF_MUTE) && k < fcap - 6) k += snprintf(facts + k, (size_t)(fcap - k), "MUTED ");
}

/* A step held (docs/M0-AUDIT.md 98): the screen is the step. No step number, since the finger is on it, and no row of
 * knob pictures. Its notes large; how hard, a number and a bar under it; a ruler of steps with the note's bar on it,
 * as long as the note and as early or late of the step's line as its micro timing; and along the bottom a tag for
 * each thing set on it: repeats, chance, a condition, its function as a sign, a lock, a mute. A step with no note of
 * its own (a ghost step: held, and only its values changed) shows the note a click would put there greyed, and its
 * bar an outline with a tint. */
static int tag(gfx *s, int x, const char *t)
{
    const int w = g_textw(t, 1) + 5;
    if (x + w > GW)
        return x;
    g_fill(s, x, 52, w, 11, 1);
    g_text(s, x + 3, 54, t, 0, 1);
    return x + w + 3;
}
static int tag_fn(gfx *s, int x, int f)                 /* a step's function as a sign, dark on a lit tag */
{
    const int y = 52;
    int i;
    if (x + 17 > GW)
        return x;
    g_fill(s, x, y, 17, 11, 1);
    switch (f) {
    case FN_RESTART:                                    /* back to the bar */
        g_fill(s, x + 3, y + 2, 2, 7, 0);
        /* fall through */
    case FN_REVERSE: {                                  /* an arrow back */
        const int a = f == FN_RESTART ? x + 6 : x + 3;
        g_hl(s, a, y + 5, x + 14 - a, 0);
        for (i = 1; i <= 3; i++)
            g_set(s, a + i, y + 5 - i, 0), g_set(s, a + i, y + 5 + i, 0);
        break;
    }
    case FN_FORWARD:
        g_hl(s, x + 3, y + 5, 11, 0);
        for (i = 1; i <= 3; i++)
            g_set(s, x + 13 - i, y + 5 - i, 0), g_set(s, x + 13 - i, y + 5 + i, 0);
        break;
    case FN_FLIP:                                       /* an arrow with two heads */
        g_hl(s, x + 3, y + 5, 11, 0);
        for (i = 1; i <= 2; i++) {
            g_set(s, x + 13 - i, y + 5 - i, 0), g_set(s, x + 13 - i, y + 5 + i, 0);
            g_set(s, x + 3 + i, y + 5 - i, 0), g_set(s, x + 3 + i, y + 5 + i, 0);
        }
        break;
    case FN_RANDOM: case FN_RNDFN:                      /* a die; two for any function at random */
        g_rect(s, x + (f == FN_RNDFN ? 2 : 4), y + 1, 9, 9, 0);
        g_set(s, x + (f == FN_RNDFN ? 4 : 6), y + 3, 0), g_set(s, x + (f == FN_RNDFN ? 6 : 8), y + 5, 0), g_set(s, x + (f == FN_RNDFN ? 8 : 10), y + 7, 0);
        if (f == FN_RNDFN)
            g_vl(s, x + 13, y + 3, 5, 0), g_hl(s, x + 12, y + 3, 3, 0);
        break;
    case FN_REPEAT:                                     /* a repeat sign: two bars and two dots */
        g_fill(s, x + 4, y + 2, 2, 7, 0), g_vl(s, x + 7, y + 2, 7, 0);
        g_fill(s, x + 10, y + 3, 2, 2, 0), g_fill(s, x + 10, y + 6, 2, 2, 0);
        break;
    default:                                            /* a leap or a jump: a hop over the steps, further the further it goes */
        for (i = 0; i < 9; i++)
            g_set(s, x + 4 + i, y + 3 + (i - 4) * (i - 4) / 4, 0);
        g_set(s, x + 11, y + 4, 0), g_set(s, x + 12, y + 7, 0), g_set(s, x + 10, y + 7, 0);
        g_hl(s, x + 3, y + 9, f == FN_LEAP ? 4 : f == FN_JUMP ? 8 : 11, 0);
        break;
    }
    return x + 20;
}
/* A held step's screen. On a return or the master (the lane owner past the tracks) the same, its step having no note
 * and no velocity: "STEP 3" large where a track's notes are named, the velocity's place left empty (the design
 * session, 273) */
static void draw_held(gfx *s, int st)
{
    const int t = C.trk, sx = c_lo() >= FD_NT, kit = !sx && P.t[t].type == TY_KIT;
    const fd_clip *c = c_clip();
    const fd_trig *g = &c->t[st];
    int idx[FD_CHORD], n = m_step_notes(c, st, idx), i, x = 2, k, w, vel, len, micro;
    const int ghost = !n;
    char nm[FD_CHORD][12], b[12];
    uint8_t pit[FD_CHORD];
    if (n) {
        for (i = 0; i < n; i++)
            pit[i] = c->n[idx[i]].pitch;
        vel = c->n[idx[0]].vel, len = c->n[idx[0]].len, micro = c->n[idx[0]].micro;
    } else {                                            /* a ghost step: what a click would put there */
        n = C.nlast[t] ? C.nlast[t] : 1;
        for (i = 0; i < n; i++)
            pit[i] = C.nlast[t] ? C.last[t][i] : (uint8_t)(kit ? 36 + (P.t[t].pad_sel & (FD_NPAD - 1)) : 60);
        vel = C.nlast[t] && C.lastv[t][0] ? C.lastv[t][0] : 100, len = FD_SUB, micro = 0;
    }
    if (sx) {                                           /* (the step's number as the screen reader says it: on its page) */
        snprintf(b, sizeof b, "STEP %d", st % 16 + 1);
        g_text(s, 2, 1, b, 1, 3);
        n = 0;
    }
    for (i = 0, w = 0; i < n; i++) {
        if (kit) snprintf(nm[i], sizeof nm[i], "%.7s", c_pad_name(t, pit[i] - 36));
        else c_note_name(t, pit[i], 0, nm[i], sizeof nm[i]);
        w += g_textw(nm[i], 3) + (i ? 6 : 0);
    }
    k = w <= 84 ? 3 : 2;
    for (i = 0; i < n; i++) {                           /* the notes: as many as there is room for, never under the velocity */
        const int nw = g_textw(nm[i], k);
        if (x + nw > 86) {
            if (i == 0) {                               /* (one long name: cut to its room) */
                nm[0][(86 - x) / (g_textw("A", k) + 1)] = 0;
                g_text(s, x, k == 3 ? 1 : 4, nm[0], 1, k);
            }
            break;
        }
        g_text(s, x, k == 3 ? 1 : 4, nm[i], 1, k);
        x += nw + 6;
    }
    if (!sx) {
        snprintf(b, sizeof b, "%d", vel);
        g_text(s, GW - g_textw(b, 2), 1, b, 1, 2);
        g_rect(s, 90, 18, 38, 4, 1);
        g_fill(s, 90, 18, vel * 38 / 127, 4, 1);
    }
    if (ghost) {                                        /* greyed: every other dot of the note and its strength */
        int gx, gy;
        for (gy = 0; gy < 24; gy++)
            for (gx = 0; gx < GW; gx++)
                if ((gx + gy) & 1)
                    g_set(s, gx, gy, 0);
    }
    for (i = 0; i < 6; i++)                             /* the ruler: a mark a step, this step's the tall one */
        g_vl(s, 4 + i * 24, 43, i == 1 ? 5 : 3, 1);
    g_dots(s, 4, 45, 121, 3);
    g_vl(s, 28, 27, 19, 1);                             /* the step itself: the line the note is early or late of */
    {
        const int x0 = 28 + micro * 24 / FD_SUB, bw = len * 24 / FD_SUB, wd = bw < 2 ? 2 : x0 + bw > 126 ? 126 - x0 : bw;
        if (ghost) {
            int gx, gy;
            g_rect(s, x0, 30, wd, 10, 1);
            for (gy = 32; gy < 39; gy += 2)
                for (gx = x0 + 2; gx < x0 + wd - 1; gx += 2)
                    g_set(s, gx, gy, 1);
        } else
            g_fill(s, x0, 30, wd, 10, 1);
        if (x0 + bw > 126)                              /* longer than the ruler: it runs off the end */
            g_fill(s, 126, 33, 2, 4, 1);
    }
    x = 2;
    if (g->ratch > 1) { snprintf(b, sizeof b, "X%d", g->ratch); x = tag(s, x, b); }
    if (g->chance < 100) { snprintf(b, sizeof b, "%d%%", g->chance); x = tag(s, x, b); }
    if (g->cond) { char cb[8]; x = tag(s, x, fd_cond_name(g->cond, cb)); }
    if (g->func) x = tag_fn(s, x, g->func);
    if (g->flags & TF_SLIDE) x = tag(s, x, "SLIDE");
    if (g->flags & TF_MUTE) x = tag(s, x, "MUTE");
    if (m_step_locks(c, st) && x + 17 <= GW) {          /* values locked to it: the mark the steps row has for them, and how many */
        snprintf(b, sizeof b, " %d", m_step_locks(c, st));
        i = x;
        x = tag(s, x, b);
        g_line(s, i + 2, 60, i + 4, 55, 0), g_line(s, i + 4, 55, i + 6, 60, 0), g_hl(s, i + 2, 60, 5, 0);
    }
}

/* The Loop screen's length (the design session, 254): its slot ends at x 111, latched or not, so the corner's mark
 * (x 115-127, shared with REC, FILL, T and S) never sits on it; double size when it fits, single when not; no spaces
 * round the plus. The spoken words are loop_text's, unchanged */
#define LOOP_LEN_ROOM 110
static void loop_len_text(int len, char *b, size_t n)
{
    const int full = len / 16, rest = len % 16;
    if (!full) snprintf(b, n, "%d STEP%s", rest, rest > 1 ? "S" : "");
    else if (rest) snprintf(b, n, "%d PAGE%s+%d", full, full > 1 ? "S" : "", rest);
    else snprintf(b, n, "%d PAGE%s", full, full > 1 ? "S" : "");
}
int ui_test_loop_fit(void)                              /* for the checks: how many lengths, 1 step to 16 pages, reach past their slot into the corner's mark */
{
    static gfx a;
    char b[20];
    int len, x, y, bad = 0;
    for (len = 1; len <= 16 * 16; len++) {
        g_clear(&a);
        loop_len_text(len, b, sizeof b);
        g_fit(&a, 2, 24, LOOP_LEN_ROOM, b, 1, 2);
        for (y = 24; y <= 45; y++)                      /* past its slot (x 112 on) anywhere down to the mark's last row */
            for (x = 112; x < GW; x++)
                if (g_get(&a, x, y)) { bad++; y = 99; break; }
    }
    return bad;
}
static void draw_loop(gfx *s)                           /* the clip's pages as boxes and its length large */
{
    const fd_clip *c = c_clip();
    const int e = m_clip_end(c), shown = C.spage[c_lo()], pp = q_page(c_lo());
    char b[20];
    int i;
    for (i = 0; i < 16; i++) {
        const int x = i * 8, y = 4;
        if (i >= c->pages && !(C.ghost && i == shown)) {
            g_set(s, x + 3, y + 5, 1);
            continue;
        }
        if (i >= c->la && i <= e) g_fill(s, x, y, 7, 11, 1);
        else g_rect(s, x, y, 7, 11, 1);
        if (i == shown)                                 /* the page shown: one line over its box (the owner, docs/M0-AUDIT.md 96) */
            g_fill(s, x, y - 3, 7, 2, 1);
        if (i == pp)
            g_inv(s, x + 2, y + 3, 3, 5);
    }
    loop_len_text(c->len, b, sizeof b);
    if (c_laning(c_lo())) {                              /* under LANES the pads set the chosen pad's lane, or every lane: its length, speed and direction */
        const int ln = P.t[C.trk].pad_sel & (FD_NLANE - 1), n = m_lane_len(c, ln);
        char w[28];
        snprintf(b, sizeof b, "%d STEP%s", n, n > 1 ? "S" : "");
        g_fit(s, 2, 24, LOOP_LEN_ROOM, b, 1, 2);
        snprintf(w, sizeof w, "%.6s %s %s%s", C.lane_all ? "ALL" : c_pad_name(C.trk, ln), FD_SPEED_NAME[m_lane_speed(c, ln)], FD_DIR_NAME[m_lane_dir(c, ln) % DIR_N], c->feel ? " TRIP" : "");
        SM(s, 2, 43, w);
    } else {
        char w[28];
        g_fit(s, 2, 24, LOOP_LEN_ROOM, b, 1, 2);
        snprintf(w, sizeof w, "%s %s%s", FD_SPEED_NAME[c->speed & 7], FD_DIR_NAME[c->dir % DIR_N], c->feel ? " TRIPLET" : "");
        SM(s, 2, 43, w);
    }
    /* The shown page's 16 steps as the note view draws them, with the playhead (the owner, docs/M0-AUDIT.md 95): the
     * direction is set here, so which way it runs is seen here. A dot is a step inside the loop, so where the loop
     * ends is still read from this row. Under LANES the playhead is the chosen pad's lane's own */
    steps_row_at(s, 54, c_laning(c_lo()) ? q_lane_step(C.trk, P.t[C.trk].pad_sel & (FD_NPAD - 1)) : q_step(c_lo()));
}

/* ------------------------------------------------------------------ the modifiers' cards (3.3) */
static void draw_mod(gfx *s, int which)                 /* Copy, Delete, Mute: a picture and one word */
{
    if (which == 0) {
        g_rect(s, 50, 4, 18, 22, 1);
        g_fill(s, 58, 10, 18, 22, 0);
        g_rect(s, 58, 10, 18, 22, 1);
        g_textc(s, 64, 42, "COPY", 1, 2);
    } else if (which == 1) {
        g_circ(s, 52, 26, 5, 1);
        g_circ(s, 76, 26, 5, 1);
        g_line(s, 55, 22, 74, 4, 1);
        g_line(s, 73, 22, 54, 4, 1);
        g_textc(s, 64, 42, "DELETE", 1, 2);
    } else {
        const int p[] = { 50, 14, 58, 14, 66, 6, 66, 30, 58, 22, 50, 22, 50, 14 };
        poly(s, p, 7);
        g_line(s, 70, 8, 82, 28, 1);
        g_line(s, 82, 8, 70, 28, 1);
        g_textc(s, 64, 42, "MUTE", 1, 2);
    }
}

/* The sound browser (docs/M0-AUDIT.md 62), as RemoteFM1 for Move draws its own: three rows, the chosen one fixed in
 * the middle with a picture at its left (Back a triangle pointing left, a folder one pointing right, a sound its
 * own small wave once the pad holds it), the rows above and below words only, nothing inverted. A turn slides the
 * rows a place under the picture in a tenth of a second. A chosen name too long for its nine letters stands a second,
 * runs along to its end, stands a second, and starts again. */
/* The battery's row, between its name and its number: a bolt while it charges, a plug while the cable is in and it does not (801) */
static void draw_cable(gfx *s, int x, int y)
{
    static const uint8_t P[2][14] = { { 0x66, 0x66, 0x66, 0xFF, 0xFF, 0xFF, 0xFF, 0x7E, 0x3C, 0x18, 0x18, 0x18, 0x0C, 0x06 },
                                      { 0x06, 0x0C, 0x0C, 0x18, 0x38, 0x30, 0x7E, 0x0C, 0x1C, 0x18, 0x30, 0x30, 0x60, 0x40 } };
    const int how = fd_power();
    int i, j;
    for (i = 0; how && i < 14; i++)
        for (j = 0; j < 8; j++)
            if (P[how - 1][i] >> (7 - j) & 1)
                g_set(s, x + j, y + i, 1);
}
static void draw_browse(gfx *s)
{
    char b[48], up[48];
    char val[16];
    const uint32_t since = C.now - C.br.moved;
    /* Where the chosen row stands. The sound browser's is always the middle one. Any other list begins at the top:
     * its first row is the top one with the cursor beside it, its last the bottom one, and between them the chosen
     * row is the middle one and the rows slide under the cursor (the owner, docs/M0-AUDIT.md 91) */
    const int flat = C.ov == OV_BROWSE, n = C.ov_n, sel = C.ov_sel;
    const int row = flat ? 1 : sel == 0 ? 0 : sel == n - 1 && n > 2 ? 2 : 1;
    const int psel = sel - C.br.dir, prow = flat ? 1 : psel <= 0 ? 0 : psel == n - 1 && n > 2 ? 2 : 1;
    const int moved = C.br.dir && since < 100u ? (sel - row) - (psel - prow) : 0;
    const int slide = moved * (int)(17u * (100u - since) * (100u - since) / 10000u);
    int i, k2;
    for (i = -3; i <= 3; i++) {
        const int k = sel + i, y = 12 + (row + i) * 17 + slide;
        int x = 22;
        if (k < 0 || k >= C.ov_n || y < -14 || y > GH || (!slide && row + i > 2) || (C.ov_edit && i))     /* (a value's row open: it stands alone) */
            continue;
        k2 = c_ov_split(k, b, sizeof b, val, sizeof val);
        if (k2) {                                       /* a setting: its name small at the left, its value at the right, both whole: large if it changes here, small if it is only a reading */
            g_text(s, x, y + 4, b, 1, 1);
            if (k2 == 1 && x + g_textw(b, 1) + 3 <= GW - 1 - g_textw(val, 2)) g_text(s, GW - 1 - g_textw(val, 2), y, val, 1, 2);     /* (SOUND OUT's BROWSER has no room beside its name: small) */
            else g_text(s, GW - g_textw(val, 1), y + 4, val, 1, 1);
            if (c_ov_battery(k)) draw_cable(s, 67, y);
            continue;
        }
        c_ov_item(k, b, sizeof b);
        for (k2 = 0; b[k2] && k2 < 47; k2++)
            up[k2] = (char)toupper((unsigned char)b[k2]);
        up[k2] = 0;
        /* Every row of a list is in the one large face (the owner, 2 December 2026: no row smaller than its neighbours).
         * A name too long for it shows its first nine letters, and all of it in time while it is the chosen one */
        if (i == 0 && !slide) {                         /* the chosen one, at rest: all of its name, in time */
            const int w = g_textw(up, 2), over = w - (GW - 22);
            if (over > 0) {
                const uint32_t run = (uint32_t)over * 40u, t = since % (2000u + run);     /* 25 dots a second */
                x -= t < 1000u ? 0 : t < 1000u + run ? (int)((t - 1000u) / 40u) : over;
            }
            g_text(s, x, y, up, 1, 2);
        } else {
            if (C.ov == OV_TOOLS)                       /* (a tool not chosen: its name alone, not a part of how much) */
                snprintf(up, sizeof up, "%s", TOOL_NAME[c_tool_at(k) % TOOL_N]);
            up[9] = 0;
            g_text(s, x, y, up, 1, 2);
        }
    }
    g_fill(s, 0, 9 + row * 17, 21, 20, 0);              /* the picture's place, clear of the names that ran under it */
    /* Every list says what it is (docs/M0-AUDIT.md 98): a lit bar along the top with its name in the small face, as a
     * device's page has. Drawn after the rows, so a row sliding in passes under it */
    g_fill(s, 0, 0, GW, 8, 1);
    g_fill(s, 0, 8, GW, 3, 0);
    g_tiny(s, 2, 1, c_ov_title(), 0, 1);
    {
        /* The cursor: its shape says what a click does on the row it stands beside (docs/M0-AUDIT.md 89). Back a
         * triangle pointing left, what leads further one pointing right, a new thing a plus, the one in use a tick,
         * what is done at once a diamond (in the settings a circle with a dot in it), what is only read a dot, a choice
         * changed where it stands a switch, a sound its own wave (docs/mockups/move-screen 4) */
        const int kind = c_ov_cur(C.ov_sel), cy = 19 + row * 17;
        if (kind == CUR_BACK || kind == CUR_OPEN) {
            for (i = 0; i < 7; i++)
                g_vl(s, kind == CUR_BACK ? 6 + i : 14 - i, cy - i, 2 * i + 1, 1);
        } else if (kind == CUR_NEW) {
            g_fill(s, 9, cy - 7, 3, 15, 1);
            g_fill(s, 3, cy - 1, 15, 3, 1);
        } else if (kind == CUR_USE) {                   /* a tick: a short stroke down, a long one up */
            for (i = 0; i < 5; i++)
                g_vl(s, 3 + i, cy - 1 + i, 3, 1);
            for (i = 0; i < 10; i++)
                g_vl(s, 8 + i, cy + 3 - i, 3, 1);
        } else if (kind == CUR_DO) {
            for (i = 0; i <= 7; i++)
                g_hl(s, 10 - i, cy - 7 + i, 2 * i + 1, 1), g_hl(s, 10 - i, cy + 7 - i, 2 * i + 1, 1);
        } else if (kind == CUR_PRESS) {                 /* a press does it: a circle with a dot in it */
            static const uint16_t RING[11] = { 0x0F8, 0x38E, 0x202, 0x603, 0x471, 0x471, 0x471, 0x603, 0x202, 0x38E, 0x0F8 };
            int j;
            for (j = 0; j < 11; j++)
                for (i = 0; i < 11; i++)
                    if (RING[j] >> i & 1)
                        g_set(s, 4 + i, cy - 5 + j, 1);
        } else if (kind == CUR_READ) {                  /* only a reading: a dot */
            g_fill(s, 7, cy - 2, 4, 4, 1);
        } else if (kind == CUR_CHOICE) {                /* a switch: a slot, and its knob at one end */
            g_rect(s, 2, cy - 5, 17, 11, 1);
            g_fill(s, 11, cy - 3, 6, 7, 1);
        } else if (kind == CUR_VALUE) {
            for (i = 0; i < 6; i++)
                g_hl(s, 10 - i, cy - 9 + i, 2 * i + 1, 1), g_hl(s, 10 - i, cy + 9 - i, 2 * i + 1, 1);
        } else if (kind == CUR_SOUND) {                 /* a sound: its wave when the pad holds it, bars of no sound's until then */
            const int t = C.br.t, slot = C.br.slot, n = slot >= 0 && C.br.loaded == C.ov_sel ? d_sample_frames(t, slot) : 0;
            const float *d = n > 1 ? d_sample_data(t, slot) : 0;
            float pk = 0.02f, col[16];
            for (i = 0; i < 16; i++) {
                float m = 0;
                int a = d ? (int)((long)i * n / 16) : 0, e = d ? (int)((long)(i + 1) * n / 16) : 0, st = e - a > 64 ? (e - a) / 64 : 1, q;
                for (q = a; d && q < e; q += st)
                    m = fabsf(d[q]) > m ? fabsf(d[q]) : m;
                col[i] = d ? m : (float)((i * 5 + 3) % 7) / 9.0f + 0.15f;
                pk = col[i] > pk ? col[i] : pk;
            }
            for (i = 0; i < 16; i++) {
                const int h = 1 + (int)(col[i] / pk * 8.0f);
                if (d) g_vl(s, 2 + i, cy - h, 2 * h, 1);
                else if (i % 2 == 0) g_vl(s, 2 + i, cy - h / 2, h, 1);
            }
        }
    }
}

/* A name being written (docs/M0-AUDIT.md 98): what it is for on a lit bar, with a die at its right while the name is a
 * made-up one; the name large, with a mark under the place the wheel stands on, or that place lit while its letter is
 * open for the wheel; the wheel's letters under it while one is being chosen, the mark's own large on a lit tile; and
 * in the lower right corner a tick beside the Capture button's sign, lit only when Right has chosen it */
static void draw_name(gfx *s)
{
    const int n = (int)strlen(C.nm), on = C.nm_ok;
    char b[2] = { 0, 0 };
    int d, i, x = 4;
    g_fill(s, 0, 0, GW, 8, 1);
    g_tiny(s, 2, 1, C.nm_for == PROJ_RENAME || C.nm_for == NM_CLIP ? "RENAME" : "SAVE AS", 0, 1);
    if (C.nm_hi && C.nm_hi < C.nm_hn && !strcmp(C.nm, C.nm_hist[C.nm_hi])) {      /* a die: five dots, dark on the bar */
        g_fill(s, 119, 0, 7, 7, 0);
        g_set(s, 120, 1, 1), g_set(s, 124, 1, 1), g_set(s, 122, 3, 1), g_set(s, 120, 5, 1), g_set(s, 124, 5, 1);
    }
    for (i = 0; i <= n && i < 11; i++, x += 11) {
        b[0] = i < n ? C.nm[i] : 0;
        if (i == C.nm_pos && !on && C.nm_edit) {
            g_fill(s, x - 2, 13, 13, 20, 1);
            g_text(s, x, 16, b, 0, 2);
        } else {
            g_text(s, x, 16, b, 1, 2);
            if (i == C.nm_pos && !on)
                g_fill(s, x - 1, 32, 11, 2, 1);
        }
    }
    if (C.nm_strip && !on)                              /* the wheel's letters, the mark's in the middle */
        for (d = -2; d <= 2; d++) {
            const int k = (C.nm_pos < n ? c_name_at(C.nm[C.nm_pos]) : 0) + d, sx = 3 + (d + 2) * 18;
            b[0] = c_name_ch(k);
            if (d == 0) {
                g_fill(s, sx - 1, 42, 16, 19, 1);
                if (b[0] == ' ') g_hl(s, sx + 2, 56, 9, 0);
                else g_text(s, sx + 2, 44, b, 0, 2);
            } else if (b[0] == ' ')
                g_hl(s, sx + 3, 56, 7, 1);              /* a space: a low bar */
            else
                g_text(s, sx + 4, 48, b, 1, 1);
        }
    {
        const int tx = 97, ty = 49, v = !on, cx = tx + 22, cy = ty + 7;
        if (on)
            g_fill(s, tx, ty, 31, 15, 1);
        for (i = 0; i < 2; i++) {
            g_line(s, tx + 4, ty + 7 + i, tx + 6, ty + 9 + i, v);
            g_line(s, tx + 6, ty + 9 + i, tx + 12, ty + 3 + i, v);
        }
        g_hl(s, cx - 5, cy - 4, 3, v), g_vl(s, cx - 5, cy - 4, 3, v), g_hl(s, cx + 3, cy - 4, 3, v), g_vl(s, cx + 5, cy - 4, 3, v);
        g_hl(s, cx - 5, cy + 4, 3, v), g_vl(s, cx - 5, cy + 2, 3, v), g_hl(s, cx + 3, cy + 4, 3, v), g_vl(s, cx + 5, cy + 2, 3, v);
        g_fill(s, cx - 1, cy - 1, 3, 3, v);
    }
}
/* The pad layouts (Shift + Step 8): one at a time, its name, the pads drawn as it lays them out, and which of how many.
 * The pads themselves are laid out so already, to be played before it is kept */
static void draw_layout(gfx *s)
{
    char b[24];
    const int kit = P.t[C.trk].type == TY_KIT;
    c_ov_item(C.ov_sel, b, sizeof b);
    g_textc(s, 64, 1, b, 1, 2);
    fd_icon(s, kit ? PIC_KITLAY : PIC_LAYOUT, 30, 18, 68, 28, 0, (float)c_lay_at(C.ov_sel), 0, C.trk);
    snprintf(b, sizeof b, "%d OF %d", C.ov_sel + 1, C.ov_n);
    g_textc(s, 64, 49, b, 1, 2);
    if (c_ov_cur(C.ov_sel) == CUR_USE) {                /* the one the track had: ticked */
        int i;
        for (i = 0; i < 5; i++)
            g_vl(s, 3 + i, 30 + i, 3, 1);
        for (i = 0; i < 10; i++)
            g_vl(s, 8 + i, 34 - i, 3, 1);
    }
}

/* ------------------------------------------------------------------ the rest views */
/* CLIP: RemoteFM4Move's session view. The eight tracks across, as the pads lie, and the four scenes on the pads down:
 * a 14 x 2 bar over the selected track (a muted one: dashed); a playing clip filled with a black play mark; a queued
 * one outlined, a lit play mark blinking in it; a stopping one filled with a black square, blinking to its outline; a
 * clip outlined; an empty slot a dot; the chosen clip in brackets (docs/mockups/move-screen 3). One the arranger plays:
 * outlined, as at rest, with a lit play mark that stays (566; its pad blue) */
static void draw_clips(gfx *s)
{
    const int bl = (C.now / 250u) & 1u, sv = c_ssview();       /* sv: among the returns, their clips on the first three columns (34 E) */
    int c, r;
    for (c = 0; c < FD_NT; c++) {
        const int x = c * 16 + 1;
        if (sv) {
            if (c == C.strk) g_fill(s, x, 0, 14, 2, 1);
            continue;
        }
        if (c == C.trk) g_fill(s, x, 0, 14, 2, 1);
        else if (P.t[c].mute) g_dots(s, x, 1, 14, 2);
    }
    for (r = 0; r < 4; r++)
        for (c = 0; c < FD_NT; c++) {
            const int sc = C.scene_top + r, x = c * 16 + 1, y = 4 + r * 15;
            if (sc >= FD_NC || (sv && c > 2))
                continue;
            const int has = sv ? !m_clip_empty(&P.sclip[c][sc]) : c_clip_has(c, sc);
            const fd_play *pq = sv ? &Q.sx[c] : &Q.tr[c];
            const int arr = has && c_arr_plays(sv ? FD_NT + c : c, sc) && pq->queued == -1;
            const int playing = Q.playing && pq->clip == sc && has && !arr, queued = pq->queued == sc;
            const int stopping = playing && pq->queued == -2;
            int k;
            if (sv ? c == C.strk && sc == P.ssel[c] : c == C.trk && sc == P.t[c].clip_sel) {  /* the chosen clip: brackets at the cell's corners, the clip smaller inside them */
                for (k = 0; k < 4; k++) {
                    g_hl(s, k & 1 ? x + 10 : x, k & 2 ? y + 12 : y, 4, 1);
                    g_vl(s, k & 1 ? x + 13 : x, k & 2 ? y + 10 : y, 3, 1);
                }
                if (playing) {
                    g_fill(s, x + 3, y + 3, 8, 7, 1);
                    if (stopping)
                        g_fill(s, x + 5, y + 5, 4, 3, 0);
                } else if (queued || has)
                    g_rect(s, x + 3, y + 3, 8, 7, 1);
                else
                    g_fill(s, x + 6, y + 5, 2, 2, 1);
                for (k = 0; k < 3 && !stopping && (playing || queued || arr); k++)
                    g_vl(s, x + 6 + k, y + 4 + k, 5 - 2 * k, !playing);
                continue;
            }
            if (playing && !(stopping && bl)) {
                g_fill(s, x, y, 14, 13, 1);
                if (stopping)                           /* a stop's square, dark */
                    g_fill(s, x + 4, y + 4, 6, 5, 0);
                for (k = 0; k < 4 && !stopping; k++)    /* the play mark, black */
                    g_vl(s, x + 5 + k, y + 3 + k, 7 - 2 * k, 0);
            } else if ((queued && !bl) || arr) {                 /* getting ready: the play mark, lit, coming and going */
                g_rect(s, x, y, 14, 13, 1);
                for (k = 0; k < 4; k++)
                    g_vl(s, x + 5 + k, y + 3 + k, 7 - 2 * k, 1);
            } else if (has || queued || playing)
                g_rect(s, x, y, 14, 13, 1);
            else
                g_fill(s, x + 6, y + 5, 2, 2, 1);
        }
}


static void icons8(gfx *s, int y0, int rh);
static void page_name(gfx *s, const char *text, int y);

/* a return's page, or the master's: its values as their pictures, a knob each, and its name in the line. The master's
 * also shows what the project costs (docs/M0-AUDIT.md 32): a bar a whole block wide, filled as far as the project is
 * reckoned at, a post where this machine's budget stands, and a mark above for the 99th block of a hundred as timed */
static void page_icon(gfx *s, int x, int y, int v);
static void page_strip(gfx *s, int n, int cur);
/* A strip's page (docs/mockups/move-screen 34 B, pictures 56 to 58): its name on the lit bar with the page's number; its
 * chain, MIX, the effects, a + while a place is free, the free places dotted, boxes 18 by 15 with the signs of part 28;
 * under it the strip's name large, or the marked box's while in the chain. In an effect's pages: its knobs, as a device's */
static int dv_hero(gfx *s);
static int dv_basics_at(gfx *s, int t, int slot, int kind, int idx);
typedef struct { gfx *g; uint8_t *b; int bw, bh, c0; } sc_cv;
static int sc_paint(sc_cv *cv, int t, int slot, int kind, int W, int H, int Y0);
const char *sx_kind_page(int st, int pl, int pg)        /* SCOPE's first page on a strip: the kind drawn, as on a track (232); else 0 */
{
    const fd_param *k;
    int kd;
    if (pg != 0 || pl < 0 || pl >= m_sx_n(&P, st) || m_sx_kind(&P, st, pl) != IN_SCOPE)
        return 0;
    k = dev_param(m_sx_dev(&P, st, pl), SC_KIND), kd = (int)lroundf(x_ins_now(FD_PT_STRIP(st), pl)[SC_KIND]);
    return k && k->choices && kd >= 0 && kd < SC_KINDS ? k->choices[kd] : 0;
}
static void dv_header(gfx *s, const fd_dev *d, const char *page, int cur);
static void dv_strip(gfx *s);
static void dv_icons(gfx *s);
static void draw_strip(gfx *s, int st)
{
    static const int CLASSIC[3] = { IN_DELAY, IN_REVERB, IN_CHORUS };
    const int n = m_sx_n(&P, st), in = C.sxin[st], sel = C.sxsel[st];
    char b[24];
    int i, j, q;
    (void)CLASSIC;
    if (c_sview()) snprintf(b, sizeof b, "%s", SP_NAME[SP_RA + st]);     /* as a track (34 D): its name alone on the bar */
    else snprintf(b, sizeof b, "MIXER: %s", SP_NAME[C.spg]);
    g_fill(s, 0, 0, GW, 8, 1);
    g_tiny(s, 2, 1, b, 0, 1);
    snprintf(b, sizeof b, "%d", C.spg - SP_TRACK + 1);
    if (!c_sview())
        g_tiny(s, 127 - g_tinyw(b, 1), 1, b, 0, 1);
    if (c_sx_trig()) {                                  /* the Trig page (a held step and a press of the wheel): its SEQ's TRIG, as a track's (256) */
        const fd_dev *d = sxb_dev(st, SXB_SEQ);
        g_fill(s, 0, 0, GW, 8, 0);
        dv_header(s, d, d->page[0].name, 0);
        dv_icons(s);
        if (c_sview())
            corner(s);
        return;
    }
    if (in == 2 && sel == SXB_MACS) {                   /* its MACROS, drawn as a track's (248) */
        g_fill(s, 0, 0, GW, 8, 0);                      /* the strip's bar cleared: the track's header draws on dark (251) */
        draw_macros_of(s, FD_NT + st);
        if (C.now < C.rstrip_until)
            page_strip(s, sxb_dev(st, sel)->npage, C.sxmacpg[st]);
        return;
    }
    if (in == 2 && sxb_mod(st, sel) >= 0) {             /* a modulator, moving, drawn as a track's (248) */
        g_fill(s, 0, 0, GW, 8, 0);                      /* (251, as MACROS) */
        draw_modz(s, FD_NT + st, sxb_mod(st, sel));
        return;
    }
    if (in == 2 && sel == SXB_SEQ) {                    /* in its SEQ's pages: as a track's device page, by the track's code (243) */
        const fd_dev *d = sxb_dev(st, SXB_SEQ);
        const int pg = C.sxqpg[st] < d->npage ? C.sxqpg[st] : 0;
        g_fill(s, 0, 0, GW, 8, 0);
        dv_header(s, d, d->page[pg].name, pg);
        dv_icons(s);
        if (C.now < C.rstrip_until)
            page_strip(s, d->npage, pg);
        if (c_sview())
            corner(s);
        return;
    }
    if (in == 2 && sel >= 1 && sel <= n) {             /* in an effect's pages: drawn by the track's own code, as the same effect on a track (docs/M0-AUDIT.md 231) */
        const fd_dev *d = m_sx_dev(&P, st, sel - 1);
        const int pg = C.sxpg[st][sel - 1] < d->npage ? C.sxpg[st][sel - 1] : 0, kind = m_sx_kind(&P, st, sel - 1), pt = FD_PT_STRIP(st);
        const char *kn = sx_kind_page(st, sel - 1, pg);
        g_fill(s, 0, 0, GW, 8, 0);                      /* (the strip's bar gives way to the effect's: DELAY:MAIN) */
        if (kind == IN_SCOPE) {                         /* inside SCOPE: the picture on the whole screen, the header over it for a moment (as dv_page; 232) */
            sc_cv cv = { s, 0, 0, 0, 0 };
            g_fill(s, 0, 0, GW, GH, 0);
            sc_paint(&cv, pt, sel - 1, IN_SCOPE, GW, GH, 0);
            if (C.now < C.schead_until) {
                g_fill(s, 0, 0, GW, 7, 0);
                dv_header(s, d, kn ? kn : d->page[pg].name, pg);
            }
            return;
        }
        dv_header(s, d, kn ? kn : d->npage ? d->page[pg].name : "", pg);
        if (dv_hero(s))
            dv_strip(s);
        else if (!dv_basics_at(s, pt, sel - 1, kind, pg))  /* SPECTRUM's and EQ 8's live picture, from the strip's place (232) */
            dv_icons(s);
        if (C.now < C.rstrip_until && d->npage > 1)
            page_strip(s, d->npage, pg);
        if (c_sview())
            corner(s);
        return;
    }
    const int nb = c_sx_boxes(st), b0 = nb <= 5 ? 0 : c_sx_pos_of(st, in == 1 ? sel : 0) - 2 < 0 ? 0 : c_sx_pos_of(st, in == 1 ? sel : 0) - 2 > nb - 5 ? nb - 5 : c_sx_pos_of(st, in == 1 ? sel : 0) - 2;     /* five at a time, the marked one among them (248) */
    for (i = 0; i < 5; i++) {                           /* along the chain as a track's belt: MACROS, SEQ, its effects, a +, MIX, its modulators, a + (241, 243, 248) */
        const int x = 11 + 22 * i, bx = b0 + i < nb ? c_sx_box_at(st, b0 + i) : -1, mark = in == 1 ? sel == bx : bx == 0;
        const uint16_t *ic = 0;
        int plus = 0;
        if (i)
            g_hl(s, x - 4, 18, 4, 1);
        if (bx == 0) ic = PL_MIX[1];
        else if (bx == SXB_SEQ) ic = PL_SEQ9;           /* its SEQ (243) */
        else if (bx == SXB_MACS) ic = PL_MAC9;          /* its MACROS, first (248) */
        else if (sxb_mod(st, bx) >= 0) ic = PL_MOD9;    /* a modulator */
        else if (bx == SXB_MODADD) plus = 1;
        else if (bx >= 1 && bx <= n) ic = PL_FX[m_sx_kind(&P, st, bx - 1) < IN_N ? m_sx_kind(&P, st, bx - 1) : 0];
        else if (bx == n + 1) plus = 1;
        if (!ic && !plus) {                             /* a free place */
            for (j = 0; j < 18; j += 2)
                g_set(s, x + j, 11, 1), g_set(s, x + j, 25, 1);
            for (j = 0; j < 15; j += 2)
                g_set(s, x, 11 + j, 1), g_set(s, x + 17, 11 + j, 1);
            continue;
        }
        if (mark) g_fill(s, x, 11, 18, 15, 1);
        else g_rect(s, x, 11, 18, 15, 1);
        if (plus)
            g_hl(s, x + 7, 18, 5, !mark), g_vl(s, x + 9, 16, 5, !mark);
        else
            for (j = 0; j < 7; j++)
                for (q = 0; q < 9; q++)
                    if (ic[j] >> (8 - q) & 1)
                        g_set(s, x + 5 + q, 15 + j, !mark);
        if ((bx >= 1 && bx <= n && m_sx_off(&P, st, bx - 1)) || (sxb_mod(st, bx) >= 0 && P.sxm[st].modoff >> sxb_mod(st, bx) & 1))      /* switched off: its box dithered, as on the belt */
            dv_grey(s, x + 1, 12, 16, 13);
    }
    {
        const char *nm = in == 1 ? (sel == 0 ? "MIX" : sel == SXB_SEQ ? "SEQ" : sel == SXB_MACS ? "MACROS" : sxb_mod(st, sel) >= 0 ? FD_MOD_NAME[P.sxm[st].mod[sxb_mod(st, sel)] % MO_N]
                                : sel == SXB_MODADD ? "ADD" : sel <= n ? m_sx_dev(&P, st, sel - 1)->name : "ADD") : SP_NAME[SP_RA + st];
        g_textc(s, 64, 36, nm, 1, 2);
    }
}
static void draw_bus(gfx *s)
{
    char name[20];
    const fd_dev *d;
    int paged, pg;
    if (c_sx_strip() >= 0) {                            /* the strips (227) */
        draw_strip(s, c_sx_strip());
        return;
    }
    if (C.spg == SP_MASTER) {
        const fd_res *q = rm_get();                   /* (under the lock the sound is made under: the cost is reckoned afresh if the project changed) */
        const int cost = q->cost > 1000 ? 1000 : q->cost, lim = q->budget > 0 ? q->budget : FD_BUDGET_MOVE, p99 = (int)(q->p99 * 1000.0f);
        icons8(s, 1, 15);
        g_rect(s, 1, 24, 126, 9, 1);
        g_fill(s, 3, 26, cost * 122 / 1000, 5, 1);
        g_vl(s, 2 + lim * 122 / 1000, 21, 15, 1);
        if (p99 > 0)
            g_fill(s, 2 + (p99 > 1000 ? 1000 : p99) * 122 / 1000, 36, 2, 4, 1);
        {                                               /* what goes out: its meter, and the limiter's work at its right end, as much as it takes off (12 dB the
                                                           width of a quarter): docs/DEVICES-PLAN.md 7.5 */
            const float m = d_meter(FD_NT) > 1 ? 1 : d_meter(FD_NT), gr = -20.0f * log10f(d_limit() > 0.0001f ? d_limit() : 0.0001f);
            const int w = (int)(sqrtf(m) * 122.0f), lw = gr <= 0.05f ? 0 : 1 + (int)((gr > 12 ? 12 : gr) / 12.0f * 30.0f);
            g_rect(s, 1, 41, 126, 5, 1);
            g_fill(s, 3, 43, w > 122 - lw ? 122 - lw : w, 1, 1);
            if (lw)
                g_fill(s, 125 - lw, 41, lw, 5, 1);
        }
        page_name(s, "MASTER", 48);
        return;
    }
    icons8(s, 1, 19);
    d = m_return_dev(&P, C.spg - SP_RA);
    /* an effect of the chains' with more pages than one (Shift and the wheel to move): the page's icon and its number at
       the right of the name, and the pages' strip for a moment after a turn (docs/mockups/move-screen 12). The slot holds
       ten letters, nine beside the icon: where the return's letter and the name do not fit it whole, the name is alone */
    paged = P.ret_ins[C.spg - SP_RA] && d->npage > 1, pg = c_ret_page(C.spg - SP_RA);
    if ((int)strlen(d->name) > 7 - paged) snprintf(name, sizeof name, "%s", d->name);
    else snprintf(name, sizeof name, "%c: %s", 'A' + C.spg - SP_RA, d->name);
    page_name(s, name, 48);
    if (paged) {
        char no[8];
        snprintf(no, sizeof no, "%d", pg + 1);
        page_icon(s, 116, 55, 1);
        g_tiny(s, 127 - g_tinyw(no, 1), 55, no, 1, 1);
        if (C.now < C.rstrip_until)
            page_strip(s, d->npage, pg);
    }
}

static void draw_session(gfx *s)
{
    int t;
    if (C.spg == SP_CLIP) {
        draw_clips(s);
        return;
    }
    if (C.spg >= SP_RA) {
        draw_bus(s);
        return;
    }


    /* A page of the mixer says which it is (docs/M0-AUDIT.md 98): LEVEL, PAN and the sends looked alike at rest. A lit
     * bar along the top with its name and which page it is, as a device's page has; a number under every track, the
     * chosen one's lit; and PAN a row of dials, not of bars */
    if (C.spg == SP_TRACK) {                            /* TRACK (docs/mockups/move-screen 30): the chosen track, its four values' signs with the
                                                           last touched knob's boxed, that value's name; a line under */
        static const char *const VN[4] = { "LEVEL", "PAN", "SEND A", "SEND B" };
        char b[12];
        int k, j, q;
        if (c_mixbank()) snprintf(b, sizeof b, "%s", C.strk == 0 ? "RET A" : C.strk == 1 ? "RET B" : "MASTER");     /* the second bank (34 C): short, beside the signs at x 47 */
        else snprintf(b, sizeof b, "TRACK %d", C.trk + 1);
        g_text(s, 0, 1, b, 1, 1);
        for (k = 0; k < 4; k++) {
            const int x = 47 + 11 * k, on = k == (C.tpar & 3);
            if (on)
                g_fill(s, x - 1, 0, 11, 9, 1);
            for (j = 0; j < 7; j++)
                for (q = 0; q < 9; q++)
                    if (PL_MIX[k + 1][j] >> (8 - q) & 1)
                        g_set(s, x + q, 1 + j, !on);
        }
        g_text(s, 128 - g_textw(VN[C.tpar & 3], 1), 1, VN[C.tpar & 3], 1, 1);
        g_hl(s, 0, 10, GW, 1);
    } else {
        char b[24];
        snprintf(b, sizeof b, "%s: %s", c_mixbank() ? "RETURNS" : "MIXER", SP_NAME[C.spg]);     /* the second bank reads RETURNS (34 C) */
        g_fill(s, 0, 0, GW, 8, 1);
        g_tiny(s, 2, 1, b, 0, 1);
        snprintf(b, sizeof b, "%d", C.spg - SP_TRACK + 1);      /* which page of the mixer it is, TRACK the first (docs/M0-AUDIT.md 207, 208) */
        page_icon(s, 127 - g_tinyw(b, 1) - 6, 1, 0);
        g_tiny(s, 127 - g_tinyw(b, 1), 1, b, 0, 1);
    }
    for (t = 0; t < FD_NT; t++) {
        const int trk = C.spg == SP_TRACK, top = trk ? 14 : 11, pg = trk ? SP_LEVEL + (C.tpar & 3) : C.spg;     /* (TRACK: its columns three rows shorter, under its line) */
        const int bank = c_mixbank(), x = t * 16 + 3, h = trk ? 36 : 39;
        int dv = DV_MIX, id = 0;
        const int has = bank ? c_mcol(t, pg, &dv, &id) : 1;
        const float mt = bank ? (t == 2 ? d_meter(FD_NT) : t < 2 ? x_ret_meter(t) : 0) : d_meter(t);
        const int lv = (int)(sqrtf(mt > 1 ? 1 : mt) * (float)h);     /* (39: rows 52 to 54 are the armed dot's, docs/M0-AUDIT.md 224) */
        const float v = bank ? (has ? dev_get(C.trk, dv, id) : 0) : dev_get(t, DV_MIX, C.spg == SP_TRACK ? C.tpar : MX_LEVEL + C.spg - SP_LEVEL);
        const int chosen = bank ? t == C.strk : t == C.trk;
        char n[2] = { (char)(bank ? "ABM     "[t] : '1' + t), 0 };
        if (bank && !has) {                             /* the second bank's empty columns: a dotted box (picture 59); A, B and M only are numbered */
            int j;
            for (j = 0; j < 9; j += 2)
                g_set(s, x + j, top, 1), g_set(s, x + j, top + h + 1, 1);
            for (j = 0; j < h + 2; j += 2)
                g_set(s, x, top + j, 1), g_set(s, x + 8, top + j, 1);
            if (t < 3) {
                if (chosen) g_fill(s, x - 1, 55, 11, 8, 1);
                g_tiny(s, x + 3, 57, n, !chosen, 1);
            }
            continue;
        }
        if (pg == SP_PAN) {                             /* a dial: its mark at the top is the middle */
            const float a = (v - 0.5f) * 2.4f;
            g_circ(s, x + 4, 30, 6, 1);
            g_vl(s, x + 4, 20, 3, 1);
            g_line(s, x + 4, 30, x + 4 + (int)lroundf(sinf(a) * 6.0f), 30 - (int)lroundf(cosf(a) * 6.0f), 1);
            meter_fill(s, t, x + 3, 44 - lv * 8 / h, 3, lv * 8 / h);  /* and what the track is sounding, small under it */
        } else {
            g_rect(s, x, top, 9, h + 2, 1);
            meter_fill(s, t, x + 2, top + 1 + h - lv, 5, lv);
            g_hl(s, x - 1, top + 1 + h - (int)(v * (float)h), 11, 1);  /* the value's mark */
        }
        if (!bank && Q.tr[t].clip >= 0 && Q.playing)
            g_fill(s, x + 11, 48, 2, 4, 1);
        if (bank ? t < 2 && (P.rmute >> t & 1) : q_shut(t))                                  /* not heard, muted or left out by a solo: the column dithered, its number whole (the owner, docs/M0-AUDIT.md 219) */
            dv_grey(s, x - 1, trk ? 12 : 9, 15, trk ? 40 : 43);
        if (!bank && q_armed(t))                        /* record armed (the chosen track always is): a dot over its number (the owner, docs/M0-AUDIT.md 224) */
            g_fill(s, x + 3, 52, 3, 3, 1);
        if (chosen)
            g_fill(s, x - 1, 55, 11, 8, 1);
        g_tiny(s, x + 3, 57, n, !chosen, 1);
        if (trk && chosen)                          /* TRACK: the target track framed, its whole column */
            g_rect(s, x - 3, 12, 15, 52, 1);
    }
}

/* ------------------------------------------------------------------ inside a device: a page's own picture */
/* Inside a device the steps row is gone (the steps are on the surface) and the page has the screen down to its name
 * line. A page that is one thing is drawn as that thing, large, and moves as its knobs turn; the others keep their
 * eight pictograms. */
#define IN_Y 48                                         /* the name line, inside a device */

/* ------------------------------------------------------------------ the device page (docs/M0-AUDIT.md 68)
 * After the owner's mockup of it ("split stage"): a header eight dots high in the small face (the device, the page, a
 * block a page); a picture of what the page's values do, 31 dots high; and the eight knobs as faders, a column a knob
 * as the knobs lie. A touched knob has the whole screen: its name on a banner, the picture with its own part marked,
 * its value large, and which of the eight it is. The pictures are made from a device's values by what those values
 * are (their pictograms), so any device with a pair of oscillators, a filter, an envelope, an LFO, a sample or a mix
 * strip gets the picture of it; a page with none of them shows its eight pictograms. */
enum { BL_NONE, BL_OSC, BL_FILTER, BL_FENV, BL_AENV, BL_LFO, BL_MIX, BL_SAMPLE, BL_VERB, BL_N };
#define TAU 6.2831853f

static const fd_param *dv_par(const fd_dev *d, int picto)   /* the device's value with that pictogram, or 0 */
{
    int i;
    for (i = 0; i < d->npar; i++)
        if (d->par[i].picto == picto)
            return &d->par[i];
    return 0;
}
static int dv_count(const fd_dev *d, int a, int b)
{
    int i, n = 0;
    for (i = 0; i < d->npar; i++)
        n += d->par[i].picto >= a && d->par[i].picto <= b;
    return n;
}
/* the picture a value belongs to in its device, if the device has enough of that picture's values to draw it */
static int dv_block(const fd_dev *d, int picto)
{
    switch (picto) {
    case PIC_WAVE1: case PIC_WAVE2: case PIC_OCT2: case PIC_DETUNE: case PIC_OSCMIX: case PIC_SUB: case PIC_NOISE: case PIC_PW:
        return dv_par(d, PIC_WAVE1) && dv_par(d, PIC_WAVE2) ? BL_OSC : BL_NONE;
    case PIC_CUTOFF: case PIC_RES: case PIC_ENVAMT: case PIC_KEYTRK:
        return dv_par(d, PIC_CUTOFF) && dv_par(d, PIC_RES) ? BL_FILTER : BL_NONE;
    case PIC_FA: case PIC_FD: case PIC_FS: case PIC_FR:
        return dv_count(d, PIC_FA, PIC_FR) >= 3 ? BL_FENV : BL_NONE;
    case PIC_AA: case PIC_AD: case PIC_AS: case PIC_AR:
        return dv_count(d, PIC_AA, PIC_AR) >= 3 ? BL_AENV : BL_NONE;
    case PIC_LRATE: case PIC_LWAVE: case PIC_LPITCH: case PIC_LCUT:
        return dv_par(d, PIC_LRATE) && (dv_par(d, PIC_LPITCH) || dv_par(d, PIC_LCUT)) ? BL_LFO : BL_NONE;
    case PIC_MIXLEVEL: case PIC_SEND1: case PIC_SEND2: case PIC_PAN:
        return dv_par(d, PIC_MIXLEVEL) ? BL_MIX : BL_NONE;
    case PIC_START: case PIC_SLEN: case PIC_LOOPA: case PIC_LOOPB: case PIC_FADEIN: case PIC_FADEOUT: case PIC_MODE: case PIC_REV: case PIC_LOOPON: case PIC_SNAP:
        return dv_par(d, PIC_START) ? BL_SAMPLE : BL_NONE;
    default:
        return BL_NONE;
    }
}
/* .. by the value itself: REVERB's, whose picture is the room (docs/M0-AUDIT.md 780) */
static int dv_block_of(const fd_target *g)
{
    static const uint8_t ROOM[RVB_NP] = { [RVB_SIZE] = 1, [RVB_DECAY] = 1, [RVB_DAMP] = 1, [RVB_PRE] = 1, [RVB_MODE] = 1, [RVB_BASS] = 1, [RVB_EARLY] = 1, [RVB_DIFFUSE] = 1 };
    if (g->d == dev_insert(IN_REVERB))
        return g->p->id < RVB_NP && ROOM[g->p->id] ? BL_VERB : BL_NONE;
    return dv_block(g->d, g->p->picto);
}
/* A value of the target's device by its pictogram, whether its page is shown or not. raw: as its knob has it, in its
 * own numbers. set: the same, 0..1. val: 0..1 as the sound is using it now (modulation and locks move it), where that
 * is known and its knob is not under the hand */
static float dv_raw(const fd_target *g, int picto, float dflt)
{
    fd_target o = *g;
    if (!(o.p = dv_par(g->d, picto)))
        return dflt;
    return c_target_get(&o);
}
static float dv_set(const fd_target *g, int picto, float dflt)
{
    const fd_param *q = dv_par(g->d, picto);
    return q ? par_norm(q, dv_raw(g, picto, 0)) : dflt;
}
static float dv_val(const fd_target *g, int picto, float dflt)
{
    const fd_param *q = dv_par(g->d, picto);
    fd_target hand;
    if (!q)
        return dflt;
    if (c_held_steps(0) || (C.pop == POP_ENC && c_target(C.pop_enc, &hand) && hand.p == q))
        return par_norm(q, dv_raw(g, picto, 0));
    {                                                   /* as it is heard: a modulator moves the picture, on any device (docs/DEVICES-PLAN.md 7.2) */
        fd_target o = *g;
        o.p = q;
        return par_norm(q, c_target_live(&o));
    }
}
static float dv_clamp(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }
static float dv_phase(void) { return (float)(C.now % 400000u) * 0.03f; }      /* the time the pictures move by, in frames */

/* one oscillator's wave at a place in its turn: saw, square, triangle, sine, as the device numbers them */
static float dv_wave(int kind, float t, float pw)
{
    t -= floorf(t);
    if (kind == 0) return 1 - 2 * t;
    if (kind == 1) return t < pw ? 1.0f : -1.0f;
    if (kind == 2) return 1 - 4 * fabsf(t - 0.5f);
    return sinf(t * TAU);
}
/* the two oscillators, the sub and the noise as the one wave they make, moving, tinted towards its middle line */
static void sc_osc(gfx *s, int x, int y, int w, int h, const fd_target *g, int bold)
{
    const int w1 = (int)lroundf(dv_raw(g, PIC_WAVE1, 0)) & 3, w2 = (int)lroundf(dv_raw(g, PIC_WAVE2, 0)) & 3, mid = y + h / 2;
    const float f2 = powf(2.0f, dv_raw(g, PIC_OCT2, 0) * 0.5f) + dv_val(g, PIC_DETUNE, 0) * 0.14f, mix = dv_val(g, PIC_OSCMIX, 0.3f);
    const float sub = dv_val(g, PIC_SUB, 0), noise = dv_val(g, PIC_NOISE, 0), pw = 0.08f + dv_val(g, PIC_PW, 0.5f) * 0.84f, ph = dv_phase();
    const int june = g->d == dev_engine(EN_JUNE), by = june ? (int)lroundf(dv_raw(g, PIC_MODE, 0)) : 0;
    const float jpw = 0.5f - 0.45f * dv_val(g, PIC_PW, 0.5f) * (by == 2 ? 1.0f : 0.5f + 0.5f * sinf(ph * 0.012f));  /* PWM BY LFO or ENV: the width shown moving */
    int i, prev = mid, fy;
    for (i = 0; i < w; i += 4)
        g_set(s, x + i, mid, 1);
    for (i = 0; i < w; i++) {
        const float t = (float)i / (float)w * 2.0f + ph * 0.025f;
        float nz = sinf((float)i * 12.9898f + ph * 3.1f) * 43758.5453f, v;
        int py, lo, hi, span;
        nz = (nz - (float)(int)nz) * noise * 0.65f;
        if (june)                                       /* JUNE: its saw and pulse added, from one phase, the sub a square under them (docs/DEVICES-PLAN.md 5.1) */
            v = dv_clamp(((w1 ? dv_wave(1, t, jpw) : 0) + (w2 ? dv_wave(0, t, 0) : 0)) * 0.4f + dv_wave(1, t * 0.5f, 0.5f) * sub * 0.4f + nz, -1, 1);
        else
            v = dv_clamp((dv_wave(w1, t, pw) * (1 - mix) + dv_wave(w2, t * f2, pw) * mix) * 0.65f + sinf(t * TAU * 0.5f) * sub * 0.55f + nz, -1, 1);
        py = (int)lroundf((float)mid - v * (float)h * 0.44f);
        if (i) {
            g_line(s, x + i - 1, prev, x + i, py, 1);
            if (bold)
                g_line(s, x + i - 1, prev + 1, x + i, py + 1, 1);
        }
        lo = py < mid ? py : mid, hi = py < mid ? mid : py, span = hi - lo > 1 ? hi - lo : 1;
        for (fy = lo + 1; fy < hi; fy++)
            g_shade(s, x + i, fy, 0.56f * (1 - (float)abs(fy - py) / (float)span * 0.72f));
        prev = py;
    }
}
/* A low-pass filter as bars two dots wide: level up to the corner, a peak as tall as the resonance, then the fall.
 * With the envelope's amount under the hand it is drawn where the envelope takes it, and a broken line stands where
 * the knob itself has the corner */
static void sc_filter(gfx *s, int x, int y, int w, int h, const fd_target *g, int envtouch)
{
    const float set = dv_set(g, PIC_CUTOFF, 0.5f), res = dv_val(g, PIC_RES, 0), env = dv_set(g, PIC_ENVAMT, 0.5f) * 2 - 1;
    const float cut = envtouch ? dv_clamp(set + env * 0.55f, 0, 1) : dv_val(g, PIC_CUTOFF, 0.5f), cx = (float)x + 6 + cut * (float)(w - 14);
    const int base = y + h - 2, maxh = h - 4, n = (w - 2) / 3;
    int b, fy;
    for (b = 0; b < n; b++) {
        const int bx = x + 1 + b * 3;
        const float c = (float)bx + 1.0f, pk = res * 0.96f * expf(-powf((c - cx + 1.5f) / 4.2f, 2.0f));
        const int bh = (int)lroundf(dv_clamp(0.54f / (1 + expf((c - cx) / ((float)w * 0.085f) * 2.5f)) + pk * 0.52f, 0, 1) * (float)maxh);
        if (bh <= 1) g_set(s, bx, base, 1);
        else g_fill(s, bx, base - bh, 2, bh + 1, 1);
    }
    if (envtouch) {
        const int rx = (int)lroundf((float)x + 6 + set * (float)(w - 14));
        for (fy = base; fy >= y + 1; fy--)
            if ((base - fy) % 4 < 2)
                g_set(s, rx, fy, !g_get(s, rx, fy));
    }
}
/* An envelope as a line with a hollow square at each of its corners. first: its attack's pictogram (PIC_FA or
 * PIC_AA). active: the part under the hand (0 attack .. 3 release), which gets a broken line down to the floor; or
 * -1. The newest note's place rides the line */
static void sc_env(gfx *s, int x, int y, int w, int h, const fd_target *g, int first, int active)
{
    const float a = dv_val(g, first, 0), d = dv_val(g, first + 1, 0.3f), su = dv_val(g, first + 2, 0.5f), r = dv_val(g, first + 3, 0.3f);
    const int base = y + h - 3, top = y + 3, span = w - 6;
    int px[5], py[5], k;
    px[0] = x + 3, py[0] = base;
    px[1] = px[0] + (int)lroundf(sqrtf(a) * (float)span * 0.28f), py[1] = top;      /* the times by their root: short ones show */
    k = (int)lroundf(sqrtf(d) * (float)span * 0.28f), px[2] = px[1] + (k > 1 ? k : 1), py[2] = (int)lroundf((float)base - su * (float)(base - top));
    k = (int)lroundf((float)span * 0.18f), px[3] = px[2] + (k > 5 ? k : 5), py[3] = py[2];
    k = (int)lroundf(sqrtf(r) * (float)span * 0.26f), px[4] = px[3] + (k > 2 ? k : 2), py[4] = base;
    if (px[4] > x + w - 2)
        px[4] = x + w - 2;
    if (active >= 0 && active <= 3) {
        const int nd = active == 0 ? 1 : active == 3 ? 3 : 2;
        if (py[nd] + 2 <= base)
            g_dash(s, px[nd], base, px[nd], py[nd] + 2, 2, 2, 1);
    }
    for (k = 0; k < 4; k++)
        g_line(s, px[k], py[k], px[k + 1], py[k + 1], 1);
    for (k = 0; k < 4; k++) {
        g_rect(s, px[k] - 1, py[k] - 1, 3, 3, 1);
        g_set(s, px[k], py[k], 0);
    }
    if (g->dv == DV_SOUND) {                            /* where the newest note is on it */
        float l, f;
        int mx, my;
        const int st = d_env(g->track, first == PIC_AA, &l);
        if (st < 0 || (st == 2 && l < 0.01f))
            return;
        l = dv_clamp(l, 0, 1);
        if (st == 0) mx = px[0] + (int)(l * (float)(px[1] - px[0]));
        else if (st == 1) {
            f = su < 0.99f ? (1 - l) / (1 - su) : 1;
            mx = f > 0.97f ? (px[2] + px[3]) / 2 : px[1] + (int)(dv_clamp(f, 0, 1) * (float)(px[2] - px[1]));
        } else {
            f = su > 0.01f ? 1 - l / su : 1;
            mx = px[3] + (int)(dv_clamp(f, 0, 1) * (float)(px[4] - px[3]));
        }
        my = base - (int)(l * (float)(base - top));
        g_fill(s, mx - 2, my - 2, 5, 5, 0);
        g_rect(s, mx - 2, my - 2, 5, 5, 1);
    }
}
/* the LFO's wave, moving: as many turns as its rate, as tall as the more it is sent to */
static void sc_lfo(gfx *s, int x, int y, int w, int h, const fd_target *g)
{
    const int shape = dv_par(g->d, PIC_LWAVE) ? (int)lroundf(dv_raw(g, PIC_LWAVE, 0)) & 3 : 0, mid = y + h / 2;
    const float rate = dv_val(g, PIC_LRATE, 0.4f), to = dv_val(g, PIC_LPITCH, 0) > dv_val(g, PIC_LCUT, 0) ? dv_val(g, PIC_LPITCH, 0) : dv_val(g, PIC_LCUT, 0);
    const float depth = to > 0.25f ? to : 0.25f, ph = dv_phase();
    int i, prev = mid;
    for (i = 0; i < w; i++) {
        const float t = (float)i / (float)w * (1.2f + rate * 3.5f) + ph * (0.015f + rate * 0.045f), fr = t - floorf(t);
        const float v = shape == 0 ? sinf(t * TAU) : shape == 1 ? 1 - 4 * fabsf(fr - 0.5f) : shape == 2 ? (fr < 0.5f ? 1.0f : -1.0f) : sinf(floorf(t * 2) * 91.7f) * 0.9f;
        const int py = (int)lroundf((float)mid - v * (float)h * 0.42f * depth);
        if (i)
            g_line(s, x + i - 1, prev, x + i, py, 1);
        prev = py;
    }
}
/* a track's strip: two pillars, left and right, as loud as its level and as its pan leans; then what it sends: echoes
 * for the first send, a cloud dying away for the second */
static void sc_mix(gfx *s, int x, int y, int w, int h, const fd_target *g)
{
    const float vol = dv_set(g, PIC_MIXLEVEL, 0.7f), pan = dv_set(g, PIC_PAN, 0.5f), s1 = dv_set(g, PIC_SEND1, 0), s2 = dv_set(g, PIC_SEND2, 0);
    const int bh = h - 4, lw = w * 42 / 100, fx = x + lw + 4, fw = w - lw - 6, base = y + h - 2;
    const float ll = dv_clamp(vol * (1.2f - pan * 0.6f), 0, 1), rl = dv_clamp(vol * (0.6f + pan * 0.6f), 0, 1);
    int k, i, j;
    g_rect(s, x + 4, y + 2, 10, bh, 1);
    g_fill(s, x + 6, y + 2 + (int)lroundf((1 - ll) * (float)(bh - 4)), 6, (int)lroundf(ll * (float)(bh - 4)), 1);
    g_rect(s, x + 18, y + 2, 10, bh, 1);
    g_fill(s, x + 20, y + 2 + (int)lroundf((1 - rl) * (float)(bh - 4)), 6, (int)lroundf(rl * (float)(bh - 4)), 1);
    g_fill(s, x + 3 + (int)lroundf(pan * 24), y, 3, 2, 1);
    g_hl(s, fx, base, fw, 1);
    for (k = 0; k < 5; k++) {
        const int th = (int)lroundf(s1 * (float)(h - 6) * powf(0.72f, (float)k));
        if (th > 0)
            g_fill(s, fx + 3 + k * (fw / 6 > 5 ? fw / 6 : 5), base - th, 2, th, 1);
    }
    if (s2 > 0.03f)
        for (i = 0; i < fw; i++) {
            const float e = expf(-(float)i / ((float)fw * (0.25f + s2 * 0.85f))) * s2;
            for (j = 0; j < (int)lroundf(e * (float)(h - 5)); j++)
                g_shade(s, fx + i, base - j - 1, e * 0.75f);
        }
}
/* The sample: its wave, solid where it is played from its start to its end, dotted where it is not. Its two ends are
 * each a broken line; the one under the hand (hand: its pictogram, or -1) is a whole one. Where it loops, the loop's
 * two ends are brackets under a line, and the one under the hand a whole line too. Played out, the slopes it comes in
 * and goes out by, as far along as each lasts. A line where its newest note is reading it.
 * With one of its four places under the hand, and a sound long enough for it to matter, the picture is drawn in
 * close about that place (docs/M0-AUDIT.md 73): an eighth of the sound, and never less than a quarter of a second;
 * a line along the bottom shows which part of the sound that is */
static void sc_sample(gfx *s, int x, int y, int w, int h, const fd_target *g, int hand)
{
    const int t = g->track, slot = P.t[t].type == TY_KIT ? m_cur_slot(&P.t[t]) : 0, mid = y + h / 2;     /* (a kit: the chosen pad's chosen layer) */
    const float st = dv_val(g, PIC_START, 0), en0 = dv_val(g, PIC_SLEN, 1), en = en0 > st ? en0 : st, at = d_smp_pos(t, slot);
    const float la = st + dv_set(g, PIC_LOOPA, 0) * (en - st), lb = st + dv_set(g, PIC_LOOPB, 1) * (en - st), total = (float)d_sample_secs(t, slot);
    const float about = hand == PIC_START ? st : hand == PIC_SLEN ? en : hand == PIC_LOOPA ? la : hand == PIC_LOOPB ? lb : -1;
    float f0 = 0, f1 = 1;
    int i;
    if (about >= 0 && total > 0) {
        const float wd = (total / 8 > 0.25f ? total / 8 : 0.25f) / total;
        if (wd < 1) {
            f0 = about - wd / 2;
            f0 = f0 < 0 ? 0 : f0 > 1 - wd ? 1 - wd : f0, f1 = f0 + wd;
        }
    }
#define SX(v) ((int)lroundf(((v) - f0) / (f1 - f0) * (float)(w - 1)))
#define SIN(v) ((v) >= f0 - 1e-6f && (v) <= f1 + 1e-6f)
    for (i = 0; i < w; i++) {
        const float u = f0 + (float)i / (float)(w - 1) * (f1 - f0);
        const int pk = (int)(d_sample_peak_in(t, slot, i, w, f0, f1) * (float)(h / 2 - 2));
        if (u >= st && u <= en) g_vl(s, x + i, mid - pk, pk * 2 + 1, 1);
        else if ((i & 1) == 0) g_set(s, x + i, mid - pk, 1), g_set(s, x + i, mid + pk, 1);
    }
    if (SIN(st)) {
        if (hand == PIC_START) g_vl(s, x + SX(st), y, h, 1);
        else g_dash(s, x + SX(st), y, x + SX(st), y + h - 1, 1, 2, 1);
    }
    if (SIN(en)) {
        if (hand == PIC_SLEN) g_vl(s, x + SX(en), y, h, 1);
        else g_dash(s, x + SX(en), y, x + SX(en), y + h - 1, 1, 2, 1);
    }
    if (dv_par(g->d, PIC_LOOPON) && dv_raw(g, PIC_LOOPON, 0) > 0.5f && dv_raw(g, PIC_MODE, 0) > 0.5f) {
        const int xa = SX(la) < 0 ? 0 : SX(la), xb = SX(lb) > w - 1 ? w - 1 : SX(lb);
        if (xb >= xa)
            g_hl(s, x + xa, y, xb - xa + 1, 1);
        if (SIN(la)) g_vl(s, x + SX(la), y, hand == PIC_LOOPA ? h : 4, 1);
        if (SIN(lb)) g_vl(s, x + SX(lb), y, hand == PIC_LOOPB ? h : 4, 1);
    }
    if (dv_par(g->d, PIC_FADEIN) && dv_raw(g, PIC_MODE, 0) < 0.5f) {
        const float secs = total * (en - st) / powf(2.0f, (dv_val(g, PIC_TUNE, 0.5f) * 48 - 24) / 12), vi = dv_set(g, PIC_FADEIN, 0), vo = dv_set(g, PIC_FADEOUT, 0);
        if (secs > 0) {                                 /* the fade in comes first; the fade out has what is left of the sound, and no more */
            const float in = vi < 0.001f ? 0 : powf(4000.0f, vi) * 0.001f / secs, out = vo < 0.001f ? 0 : powf(4000.0f, vo) * 0.001f / secs;
            const float ui = (in > 1 ? 1 : in) * (en - st), uo = out * (en - st) > en - st - ui ? en - st - ui : out * (en - st);
            const int i0 = SX(st), i1 = SX(st + ui), o0 = SX(en - uo), o1 = SX(en);
            for (i = i0; i <= i1 && i1 > i0; i++)       /* drawn so that they show over the wave and over the dark alike */
                if (i >= 0 && i < w) {
                    const int py = y + h - 1 - (h - 1) * (i - i0) / (i1 - i0);
                    g_set(s, x + i, py, !g_get(s, x + i, py));
                }
            for (i = o0; i <= o1 && o1 > o0; i++)
                if (i >= 0 && i < w) {
                    const int py = y + (h - 1) * (i - o0) / (o1 - o0);
                    g_set(s, x + i, py, !g_get(s, x + i, py));
                }
        }
    }
    if (at >= 0 && SIN(at))                             /* where it is reading: a line that shows over the wave and over the dark alike */
        for (i = 0; i < h; i++)
            g_set(s, x + SX(at), y + i, !g_get(s, x + SX(at), y + i));
    if (f1 - f0 < 0.999f) {                             /* drawn in close: which part of the sound this is, along the bottom */
        g_fill(s, x, y + h - 2, w, 2, 0);
        g_dots(s, x, y + h - 1, w, 3);
        g_hl(s, x + (int)(f0 * (float)(w - 1)), y + h - 1, (int)((f1 - f0) * (float)(w - 1)) > 2 ? (int)((f1 - f0) * (float)(w - 1)) : 2, 1);
    }
#undef SX
#undef SIN
}
/* What is drawn in a box, greyed: every other dot taken out. For a picture, a pictogram or a value that does nothing as
 * things stand (a filter with no filter chosen). Greyed says it; nothing is drawn through it (docs/M0-AUDIT.md 72) */
static void dv_grey(gfx *s, int x, int y, int w, int h)
{
    int i, j;
    for (j = 0; j < h; j++)
        for (i = 0; i < w; i++)
            if ((x + i + y + j) & 1)
                g_set(s, x + i, y + j, 0);
}
/* REVERB's room: the sound, PREDELAY's gap, the early reflections, and the tail behind them as DECAY lets it fall. Time is
 * drawn in close at its start, so the first milliseconds and twelve seconds both show. hand: the value turned (RVB_*), its own part marked */
static void sc_verb(gfx *s, int x, int y, int w, int h, const fd_target *g, int hand)
{
    float v[RVB_NP], sec, pre, sz;
    fd_target o = *g;
    int i, k, mode, base = y + h - 2, tall = h - 4, x0 = x + 3, xs, xe;
#define VX(t) (x0 + (int)lroundf(powf((t) / 12.2f, 0.35f) * (float)(w - 6)))
#define VT(i) (12.2f * powf((float)((i) - x0) / (float)(w - 6), 1 / 0.35f))
    for (i = 0; i < RVB_NP; i++)
        o.p = dev_param(g->d, i), v[i] = o.p ? c_target_get(&o) : 0;
    mode = (int)lroundf(v[RVB_MODE]), pre = v[RVB_PRE] * 0.2f, sz = 0.6f + 0.9f * v[RVB_SIZE];
    sec = mode == RVM_CLASSIC ? 0.098f * sz / -log10f(0.72f + 0.265f * v[RVB_DECAY]) : vb_seconds(v[RVB_DECAY]);      /* (CLASSIC's: its combs' mean turn and what each gives back) */
    xs = VX(pre) + 2, xe = VX(pre + sec);
    xe = xe > x + w - 3 ? x + w - 3 : xe;
    g_hl(s, x, base + 1, w, 1);
    g_fill(s, x0 - 2, base - tall + 1, 2, tall, 1);     /* the sound */
    for (i = xs; i <= xe; i++) {                        /* the tail: as thick as DIFFUSE makes it */
        const float dn = (VT(i) - pre) / sec;
        const int hh = (int)lroundf((1 - dv_clamp(dn, 0, 1)) * (float)tall * 0.8f), thin = mode == RVM_CLASSIC || v[RVB_DIFFUSE] < 0.5f;
        for (k = 0; k < hh; k++)
            if (k == hh - 1 || (thin ? ((i + 2 * k) & 3) == 0 : ((i + k) & 1) == 0))
                g_set(s, i, base - k, 1);
    }
    if (mode != RVM_CLASSIC)
        for (k = 0; k < 6; k++) {                       /* the first reflections, clear of the tail */
            float lv;
            const float ms = vb_early(mode, v[RVB_SIZE], k, &lv);
            const int hh = (int)lroundf(lv * (0.55f + 0.45f * v[RVB_EARLY]) * (v[RVB_EARLY] < 0.5f ? 2 * v[RVB_EARLY] : 1) * (float)tall), at = VX(pre + ms * 0.001f) + 1;
            if (hh > 2 && at < x + w - 2)
                g_fill(s, at - 1, base - hh, 3, hh + 1, 0), g_vl(s, at, base - hh, hh + 1, 1);
        }
    if ((hand == RVB_DAMP || hand == RVB_BASS) && mode != RVM_CLASSIC) {      /* the highs' own fall, or the lows' */
        const float end = sec * (hand == RVB_DAMP ? 1 - 0.85f * v[RVB_DAMP] : 0.4f * powf(4, v[RVB_BASS]));
        for (i = xs; i < x + w - 2; i++) {
            const float dn = (VT(i) - pre) / end;
            if (dn > 1)
                break;
            g_fill(s, i, base - (int)lroundf((1 - dv_clamp(dn, 0, 1)) * (float)tall * 0.8f) - 1, 1, 3, 1);
        }
    }
    if (hand == RVB_PRE || hand == RVB_DECAY)           /* where the room begins, or where it has gone */
        g_dash(s, hand == RVB_PRE ? xs : xe, base, hand == RVB_PRE ? xs : xe, y, 2, 2, 1);
#undef VX
#undef VT
}
/* one picture in its box. hand: the pictogram of the value under the hand, or -1 */
static void sc_block(gfx *s, int b, int x, int y, int w, int h, const fd_target *g, int hand)
{
    switch (b) {
    case BL_OSC: sc_osc(s, x, y, w, h, g, hand == PIC_WAVE1 || hand == PIC_WAVE2 || hand == PIC_PW); break;
    case BL_FILTER: sc_filter(s, x, y, w, h, g, hand == PIC_ENVAMT); break;
    case BL_FENV: sc_env(s, x, y, w, h, g, PIC_FA, hand >= PIC_FA && hand <= PIC_FR ? hand - PIC_FA : -1); break;
    case BL_AENV: sc_env(s, x, y, w, h, g, PIC_AA, hand >= PIC_AA && hand <= PIC_AR ? hand - PIC_AA : -1); break;
    case BL_LFO: sc_lfo(s, x, y, w, h, g); break;
    case BL_MIX: sc_mix(s, x, y, w, h, g); break;
    case BL_SAMPLE: sc_sample(s, x, y, w, h, g, hand); break;
    case BL_VERB: sc_verb(s, x, y, w, h, g, hand >= 0 ? g->p->id : -1); break;
    default: break;
    }
}
/* The page's picture, from y 9 to 40: the pictures two or more of its knobs belong to, the first two of them as the
 * knobs lie; one alone has the width. 0: the page has none, and its pictograms are drawn instead */
static int dv_hero(gfx *s)
{
    fd_target g, base;
    int bl[2] = { 0, 0 }, cnt[BL_N] = { 0 }, use[BL_N] = { 0 }, n = 0, i, have = 0, level = 0;
    for (i = 0; i < 8; i++)
        if (c_target(i, &g) && !g.trig) {
            const int b = dv_block_of(&g);
            if (!have)
                base = g, have = 1;
            cnt[b]++;
            use[b] += !c_idle(&g, 0);                   /* a picture all of whose knobs do nothing as things stand is drawn greyed */
            level |= g.p->picto == PIC_LEVEL;
        }
    for (i = 0; i < 8 && n < 2; i++)
        if (c_target(i, &g) && !g.trig) {
            const int b = dv_block_of(&g);
            if (b && cnt[b] >= 2 && b != bl[0])
                bl[n++] = b;
        }
    if (!n)
        return 0;
    if (n == 2) {
        sc_block(s, bl[0], 2, 9, 60, 31, &base, -1);
        if (!use[bl[0]])
            dv_grey(s, 2, 9, 60, 31);
        sc_block(s, bl[1], 66, 9, 60, 31, &base, -1);
        if (!use[bl[1]])
            dv_grey(s, 66, 9, 60, 31);
        g_vl(s, 64, 10, 29, 1);
    } else if (bl[0] == BL_AENV && level) {             /* an envelope and the level it rises to: a pillar beside it */
        const int lv = (int)lroundf(dv_val(&base, PIC_LEVEL, 0.8f) * 27);
        sc_block(s, bl[0], 2, 9, 104, 31, &base, -1);
        g_rect(s, 113, 9, 12, 31, 1);
        g_fill(s, 115, 38 - lv, 8, lv, 1);
    } else {
        sc_block(s, bl[0], 2, 9, 124, 31, &base, -1);
        if (!use[bl[0]])
            dv_grey(s, 2, 9, 124, 31);
    }
    return 1;
}
/* a kit under LANES, its sequencer's header: the chosen pad's name, cut to ten letters, never smaller (docs/mockups/lanes-move) */
static int lanes_pad(char *pad)
{
    pad[0] = 0;
    if (!c_laning(C.trk) || C.dev[C.trk] != DV_SEQ || c_sx_strip() >= 0)     /* (a strip's effect: the track behind has no say in it, 231) */
        return 0;
    snprintf(pad, 11, "%s", c_pad_name(C.trk, P.t[C.trk].pad_sel & (FD_NPAD - 1)));
    return 1;
}
/* the sign that the screen in front has the steps: four step buttons, on rows 2 to 4 (docs/mockups/move-screen 13) */
static void steps_sign(gfx *s, int x, int v)
{
    int i;
    for (i = 0; i < 4; i++)
        g_fill(s, x + 3 * i, 2, 2, 3, v);
}
/* .. on a front with no header: a lit tag at the top left with the device's name */
static void steps_tag(gfx *s, int t)
{
    const char *n = c_dev(t)->name;
    if (!c_steps_own(t))
        return;
    g_fill(s, 0, 0, 15 + g_tinyw(n, 1) + 2, 7, 1);
    steps_sign(s, 1, 0);
    g_tiny(s, 15, 1, n, 0, 1);
}
static void page_icon(gfx *s, int x, int y, int v)             /* a sheet with its corner cut and a slot, 4 by 5 */
{
    static const uint8_t PG[5] = { 7, 15, 9, 15, 15 };      /* a bit a dot, the left one first */
    int i, j;
    for (i = 0; i < 5; i++)
        for (j = 0; j < 4; j++)
            if (PG[i] >> j & 1)
                g_set(s, x + j, y + i, v);
}
/* the header, one for every device (docs/mockups/move-screen 2): DEVICE:PAGE; at the right a page's icon and which page
 * it is, ending at x 126, with no count. One page: neither. The front item (before page 1): the icon alone. How many
 * pages there are is the strip's to say, for a moment, after the page changes (page_strip) */
static void dv_header(gfx *s, const fd_dev *d, const char *page, int cur)
{
    char tag[16], pn[24], pad[12], no[8] = "";
    int i, x, room, ix = GW;
    snprintf(tag, sizeof tag, "%.13s", d == dev_of(C.trk, DV_SOUND) && P.t[C.trk].type == TY_SYNTH && c_needs(C.trk, -1, 1) ? c_needs(C.trk, -1, 1) : d->name);     /* (an instrument not loaded here: its name, in its place) */
    if ((!page || strcmp(page, "CLIP")) && lanes_pad(pad))     /* LANES: the chosen pad's name in its place, at rest, on TRIG and on LANE; CLIP's values are the clip's, so it stays LANES (docs/mockups/lanes-move, the last section) */
        snprintf(tag, sizeof tag, "%s", pad);
    if (!page) {                                        /* at the chain: the wheel goes from device to device, so the marks are
                                                           the chain's boxes, small, and the page has no name */
        int ch[NCHAIN];
        const int nc = c_chain(C.trk, ch);
        x = g_tiny(s, 1, 1, tag, 1, 1);
        if (c_dev_off(C.trk, C.dev[C.trk])) {           /* switched off: said beside its name, dark on a lit tag */
            g_fill(s, x + 1, 0, 15, 7, 1);
            g_tiny(s, x + 3, 1, "OFF", 0, 1);
        }
        for (i = 0; i < nc; i++) {
            const int bx = 127 - (nc - i) * 5;
            if (ch[i] == C.dev[C.trk]) g_fill(s, bx, 1, 3, 5, 1);
            else g_fill(s, bx, 3, 3, 1, 1);
        }
        for (x = 0; x < GW; x += 2)
            g_set(s, x, 7, 1);
        return;
    }
    if (d->npage > 1) {
        if (cur >= 0)
            snprintf(no, sizeof no, "%d", cur + 1);
        ix = 127 - g_tinyw(no[0] ? no : "1", 1) - 6;
        page_icon(s, ix, 1, 1);
        if (no[0])
            g_tiny(s, ix + 6, 1, no, 1, 1);
    }
    room = ix - 2 - (g_tinyw(tag, 1) + 4);
    snprintf(pn, sizeof pn, "%s", page);
    while (pn[0] && g_tinyw(pn, 1) > room)
        pn[strlen(pn) - 1] = 0;
    x = g_tiny(s, 1, 1, tag, 1, 1);
    if (pn[0]) {
        g_set(s, x, 2, 1), g_set(s, x, 4, 1);
        x = g_tiny(s, x + 3, 1, pn, 1, 1);
    }
    if (c_steps_own(C.trk) && d == c_dev(C.trk))        /* this page has the steps */
        steps_sign(s, x + 2, 1);
    g_inv(s, 0, 0, GW, 7);                              /* inside the device: its header lit, dark words on it, so that being in is seen at once
                                                           (the owner, docs/M0-AUDIT.md 91). At the chain it is words on the dark, over a dotted line */
}
/* the pages, along the very bottom for a moment after the page changes: a bar a page on row 63, this page's two rows
 * high; dark round them by a dot (docs/mockups/move-screen 2) */
static void page_strip(gfx *s, int n, int cur)
{
    const int w = n * 7 - 1, x0 = (129 - w) / 2;
    int i;
    if (n < 1)
        return;
    g_fill(s, x0 - 1, 61, w + 2, 3, 0);
    for (i = 0; i < n; i++)
        g_fill(s, x0 + i * 7, i == cur ? 62 : 63, 6, i == cur ? 2 : 1, 1);
}
/* the header over a view that draws its own picture: a front item, or a page with one */
static void head_over(gfx *s, int t)
{
    const fd_dev *d = c_dev(t);
    const int pg = C.page[t][C.dev[t]];
    const char *name = pg < 0 ? "" : page_title(t, d, pg);
    if (sc_kind_name(t))                                /* SCOPE's first page: the kind that is drawn (docs/M0-AUDIT.md 197) */
        name = sc_kind_name(t);
    g_fill(s, 0, 0, GW, 7, 0);
    dv_header(s, d, name, pg);
}
/* the eight knobs as faders, a column a knob, from y 43 to 61: a dotted rail, a cap with a slit across it where the
 * value is, a tick at the middle of one that goes both ways. A knob with no job has no rail */
static void dv_strip(gfx *s)
{
    int i, y;
    for (i = 0; i < 8; i++) {
        const int cx = i * 16 + (i >= 4 ? 1 : 0) + 7;
        fd_target g;
        int cap;
        if (!c_target(i, &g))
            continue;
        for (y = 44; y < 61; y += 2)
            g_set(s, cx, y, 1);
        g_hl(s, cx - 1, 43, 3, 1);
        g_hl(s, cx - 1, 61, 3, 1);
        if (g.p->curve == CV_BI || g.p->unit == U_PAN || (g.p->kind == K_INT && g.p->min < 0 && g.p->max > 0))
            g_hl(s, cx - 3, 52, 7, 1);
        cap = 43 + 14 - (int)lroundf(dv_clamp(par_norm(g.p, c_target_get(&g)), 0, 1) * 14);
        if (c_idle(&g, 0)) {                            /* a knob that does nothing as things stand: its cap greyed */
            g_fill(s, cx - 4, cap, 9, 5, 1);
            dv_grey(s, cx - 4, cap, 9, 5);
            continue;
        }
        g_fill(s, cx - 4, cap, 9, 5, 1);
        g_hl(s, cx - 3, cap + 2, 7, 0);
    }
    for (y = 44; y <= 60; y += 3)
        g_set(s, 64, y, 1);
}
/* A page with no picture of its own: its eight pictograms, large, two rows of four as the knobs lie, each with its name
 * under it. Each shows its value, so there are no faders under them; one that does nothing as things stand is greyed */

/* A knob's name under its picture has a cell of 32 dots, and eight letters fill it edge to edge: two long names side by
 * side read as one word (NOTES TOMIDI OUT), and a ninth letter was cut (CONDITIO). So a name is brought to seven. Its
 * space stays, so two words never run into one (LFO1WAV, AMOUNTA, BENDVCF: review H): first a word's usual short form,
 * the longest word first (AMT A, L1 WAVE); then the vowels of its longest word from the right, never a word's first
 * letter (BND VCF); only a single word loses vowels of its own (THRSHLD) */
static void lab_fit_to(char *out, int cap, const char *l, int most)      /* most: the letters there is room for */
{
    static const char *const WHOLE[][2] = { { "NOTES TO", "ALSO TO" }, { "CONDITION", "COND" }, { "FUNCTION", "FUNC" }, { "STIFFNESS", "STIFF" },
                                            { "RESONANCE", "RES" }, { "FILTER ENV", "FLT ENV" }, { "SUB TO F2", "SUB F2" }, { "TRANSP LEN", "TRN LEN" } };
    static const char *const ONE[][2] = { { "FEEDBACK", "FDBK" }, { "PREDELAY", "PRE" }, { "VELOCITY", "VEL" } };
    static const char *const WORD[][2] = { { "ATTACK", "ATK" }, { "RELEASE", "REL" }, { "SUSTAIN", "SUS" }, { "DECAY", "DEC" }, { "AMOUNT", "AMT" },
        { "DETUNE", "DET" }, { "SPREAD", "SPRD" }, { "UNISON", "UNI" }, { "SOURCE", "SRC" }, { "TARGET", "TGT" }, { "CUTOFF", "CUT" }, { "DEPTH", "DPTH" },
        { "DELAY", "DLY" }, { "FILTER", "FILT" }, { "LFO1", "L1" }, { "LFO2", "L2" }, { "LEVEL", "LVL" }, { "START", "STRT" }, { "OCTAVE", "OCT" },
        { "TRANSP", "TRNSP" }, { "STRUM", "STRM" }, { "SCALE", "SCL" }, { "LOOP", "LP" }, { "RATE", "RT" }, { "TIME", "TM" }, { "MODE", "MOD" },
        { "TRACK", "TRK" }, { "SHAPE", "SHP" }, { "WAVE", "WAV" }, { "PITCH", "PTCH" }, { "FADE", "FD" }, { "FROM", "FRM" }, { "DIST", "DST" },
        { "SUST", "SUS" }, { "PICK", "PCK" }, { "BEND", "BND" }, { "BODY", "BDY" }, { "TABLE", "TBL" },
        { "DPTH", "DPT" }, { "FILT", "FLT" }, { "PTCH", "PCH" }, { "STRT", "ST" } };     /* (the last four: shorter again when still too long) */
    char w[4][16], b[24];
    int nw = 0, i, k, n;
    for (i = 0; i < (int)(sizeof WHOLE / sizeof WHOLE[0]); i++)
        if (!strcmp(l, WHOLE[i][0])) {
            snprintf(out, (size_t)cap, "%s", WHOLE[i][1]);
            return;
        }
    {                                                   /* its words */
        const char *p = l;
        while (*p && nw < 4) {
            const size_t m = strcspn(p, " ");
            snprintf(w[nw++], sizeof w[0], "%.*s", (int)(m < 15 ? m : 15), p);
            p += m;
            while (*p == ' ')
                p++;
        }
    }
    for (i = 0; i < nw; i++)                            /* one short form a word, on every device (docs/mockups/move-screen 7) */
        for (k = 0; k < (int)(sizeof ONE / sizeof ONE[0]); k++)
            if (!strcmp(w[i], ONE[k][0]))
                snprintf(w[i], sizeof w[0], "%s", ONE[k][1]);
    for (;;) {
        int best = -1, bl = 0;
        b[0] = 0;
        for (i = 0; i < nw; i++)
            snprintf(b + strlen(b), sizeof b - strlen(b), "%s%s", i ? " " : "", w[i]);
        n = (int)strlen(b);
        if (n <= most || nw < 2)
            break;
        for (i = 0; i < nw; i++)                        /* the longest word with a short form */
            for (k = 0; k < (int)(sizeof WORD / sizeof WORD[0]); k++)
                if (!strcmp(w[i], WORD[k][0]) && (int)strlen(w[i]) > bl)
                    best = i, bl = (int)strlen(w[i]);
        if (best >= 0) {
            for (k = 0; strcmp(w[best], WORD[k][0]); k++)
                ;
            snprintf(w[best], sizeof w[0], "%s", WORD[k][1]);
            continue;
        }
        for (i = 0; i < nw; i++)                        /* else the longest word of five letters or more loses a vowel */
            if ((int)strlen(w[i]) > bl)
                best = i, bl = (int)strlen(w[i]);
        if (bl >= 5) {
            for (k = bl - 1; k > 0 && !strchr("AEIOU", w[best][k]); k--)
                ;
            if (k > 0) {
                memmove(w[best] + k, w[best] + k + 1, strlen(w[best] + k));
                continue;
            }
        }
        for (i = 1, k = (int)strlen(w[0]); i < nw; i++) /* else the words run together, as before */
            snprintf(w[0] + k, sizeof w[0] - (size_t)k, "%s", w[i]), k = (int)strlen(w[0]);
        nw = 1;
    }
    while (n > most) {                                     /* one word: its vowels from the right, never its first letter */
        for (i = n - 1; i > 0; i--)
            if (strchr("AEIOU", b[i]))
                break;
        if (i <= 0) { b[most] = 0; break; }
        memmove(b + i, b + i + 1, strlen(b + i)), n--;
    }
    snprintf(out, (size_t)cap, "%s", b);
}
static void lab_fit(char out[9], const char *l) { lab_fit_to(out, 9, l, 7); }
/* A page of pictures with no picture of its own (docs/M0-AUDIT.md 98): each knob's name stands over its picture, as the
 * page beside the unit has a label over its knob, and the picture is small, 24 dots of its cell's 32, so that there is
 * air between neighbours and a clear band between a picture and the next row's names. y0: the first row's names;
 * pitch: from a row to the next. A track's level is the wedge a level is turned on, not the meter */
static void icons_named(gfx *s, int y0, int pitch)
{
    const float ph = anim_ph();
    int i;
    for (i = 0; i < 8; i++) {
        const int cx = (i % 4) * 32, y = y0 + (i / 4) * pitch;
        fd_target g;
        float raw, v;
        char lab[9];
        if (!c_target(i, &g))
            continue;
        raw = c_target_get(&g), v = par_norm(g.p, raw);
        lab_fit(lab, c_par_label(&g));
        g_tiny(s, cx + (32 - g_tinyw(lab, 1)) / 2, y, lab, 1, 1);
        env_said(&g);
        fd_icon(s, g.p->picto == PIC_MIXLEVEL ? PIC_LEVEL : g.p->picto, cx + 4, y + 8, 24, 12, picto_live(&g, i, v), raw, ph, g.track);
        fd_icon_env(-1, 0);
        if (c_idle(&g, 0))
            dv_grey(s, cx + 1, y + 8, 30, 13);          /* (its picture alone: its name stays to be read, docs/mockups/move-screen 6) */
    }
}
static void title_bar(gfx *s, const char *t)            /* a page's name on a lit bar along the top, in the small face */
{
    g_fill(s, 0, 0, GW, 8, 1);
    g_tiny(s, 2, 1, t, 0, 1);
}
static void dv_icons(gfx *s) { icons_named(s, 11, 27); }
/* SCOPE and SPECTRUM at rest (docs/DEVICES-PLAN.md 10.1, 10.2): the wave, big; or 32 bars. Asking for them is what
 * makes the engine keep the frames, so this is the only place they are asked for on the Move */
static float bclamp(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }
/* SCOPE's and SPECTRUM's picture, at any size (docs/M0-AUDIT.md 186): onto the Move's screen (cv.g, as it always was:
 * 128 by 51 from row 13), or the FM-1's VIEW (cv.b: bw by bh dots of 0 and 1, the columns c0 .. c0 + bw - 1 of a W by H
 * picture; the art drawn finer by fd_artfine). At 128 by 51 every place below is what it was before it took sizes */
static void cv_fill(sc_cv *c, int x, int y, int w, int h)
{
    if (c->g) {
        g_fill(c->g, x, y, w, h, 1);
        return;
    }
    x -= c->c0;
    for (int j = y < 0 ? 0 : y; j < y + h && j < c->bh; j++)
        for (int i = x < 0 ? 0 : x; i < x + w && i < c->bw; i++)
            c->b[j * c->bw + i] = 1;
}
static void cv_line(sc_cv *c, int x0, int y0, int x1, int y1)
{
    if (c->g) {
        g_line(c->g, x0, y0, x1, y1, 1);
        return;
    }
    const int dx = abs(x1 - x0), dy = -abs(y1 - y0), sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1;
    int e = dx + dy;
    for (;;) {
        cv_fill(c, x0, y0, 1, 1);
        if (x0 == x1 && y0 == y1)
            break;
        const int e2 = 2 * e;
        if (e2 >= dy)
            e += dy, x0 += sx;
        if (e2 <= dx)
            e += dx, y0 += sy;
    }
}
static const float *pl_vals(int t, int slot);
static int sc_paint(sc_cv *cv, int t, int slot, int kind, int W, int H, int Y0)
{
    const float *v;
    int i;
    const int i0 = cv->g ? 0 : cv->c0, i1 = cv->g ? W : (cv->c0 + cv->bw < W ? cv->c0 + cv->bw : W);
    if (kind == IN_SCOPE && x_ins_now(t, slot)[SC_KIND] >= 1.5f) {        /* (the kind as it plays now: a lock may hold another, 166) */
        static const uint8_t BAY[4] = { 0, 2, 3, 1 };   /* the dithers' order in a 2 by 2: one dot, two across, three, all */
        static const uint8_t BAY4[16] = { 0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5 };
        int j, n, k;
        if (!(v = x_scope_art(t, slot, W, H)))
            return 0;
        k = (int)v[0], n = (int)v[7];
        if (k == SC_FEVER) {                            /* FEVER DREAM: its paintings, walked (fever.c), dithered four by four as the visualizer does */
            const uint8_t *L = fever_levels(t * 8 + slot, W, H, v, x_ins_now(t, slot));
            for (j = 0; j < H; j++)
                for (i = i0; i < i1; i++)
                    if (L[j * W + i] > BAY4[(j & 3) * 4 + (i & 3)])
                        cv_fill(cv, i, Y0 + j, 1, 1);
        }
        if (k == SC_LIGHT) {                            /* LIGHTHOUSE: its film, travelled and lit (lhouse.c), dithered the same way (169) */
            const uint8_t *L = lhouse_levels(t * 8 + slot, W, H, v, x_ins_now(t, slot));
            if (!L && cv->g)
                g_textc(cv->g, 64, Y0 + H / 2 - 4, "NO FILM", 1, 1);
            for (j = 0; L && j < H; j++)
                for (i = i0; i < i1; i++)
                    if (L[j * W + i] > BAY4[(j & 3) * 4 + (i & 3)])
                        cv_fill(cv, i, Y0 + j, 1, 1);
        }
        if (k == SC_ZOE) {                              /* ZOETROPE: the loop that plays, in greys (zoe.c), dithered the same way (170) */
            const float *zp = x_ins_now(t, slot);
            const uint8_t *L = zoe_levels(t * 8 + slot, W, H, v, zp);
            const int pm = 1 + fd_zoe_pixel(zp[SC_GAIN]);  /* PIXEL: a pixel is this many dots across, and the pattern is by pixel, so each is all lit or all dark */
            if (!L && cv->g)
                g_textc(cv->g, 64, Y0 + H / 2 - 4, "NO LOOPS", 1, 1);
            for (j = 0; L && j < H; j++)
                for (i = i0; i < i1; i++) {
                    const int fine = fd_artfine.wv > 0, bi = pm > 1 ? (fine ? i * 128 / W : i) / pm : i, bj = pm > 1 ? (fine ? j * 51 / H : j) / pm : j;     /* (finer: the pattern by the Move's pixel) */
                    if (L[j * W + i] > BAY4[(bj & 3) * 4 + (bi & 3)])
                        cv_fill(cv, i, Y0 + j, 1, 1);
                }
        }
        if (k == 2 || k == 5)                           /* FRACTAL, PLASMA: each cell its dither level */
            for (j = 0; j < H; j++)
                for (i = i0; i < i1; i++)
                    if ((int)v[8 + j * W + i] > BAY[(i & 1) + 2 * (j & 1)])
                        cv_fill(cv, i, Y0 + j, 1, 1);
        if (k == 3)                                     /* TUNNEL: the rectangles, SQUARE, ROUND (corners cut) or DIAMOND */
            for (j = 0; j < n; j++) {
                const float sz = v[8 + 3 * j], hw = sz * (W / 2 - 1), hh = sz * (H / 2.0f), cx = W / 2 + v[9 + 3 * j] * (W / 2 - 1), cy = Y0 + H / 2.0f + v[10 + 3 * j] * (H / 2.0f);
                const int shape = (int)v[4];
                if (hw < 1)
                    continue;
                if (shape == 2) {
                    cv_line(cv, (int)(cx - hw), (int)cy, (int)cx, (int)(cy - hh)), cv_line(cv, (int)cx, (int)(cy - hh), (int)(cx + hw), (int)cy);
                    cv_line(cv, (int)(cx + hw), (int)cy, (int)cx, (int)(cy + hh)), cv_line(cv, (int)cx, (int)(cy + hh), (int)(cx - hw), (int)cy);
                } else {
                    const int c = shape == 1 ? (int)(hh * 0.4f) : 0, x0 = (int)(cx - hw), x1 = (int)(cx + hw), y0 = (int)(cy - hh), y1 = (int)(cy + hh);
                    cv_line(cv, x0 + c, y0, x1 - c, y0), cv_line(cv, x0 + c, y1, x1 - c, y1), cv_line(cv, x0, y0 + c, x0, y1 - c), cv_line(cv, x1, y0 + c, x1, y1 - c);
                    if (c) cv_line(cv, x0, y0 + c, x0 + c, y0), cv_line(cv, x1 - c, y0, x1, y0 + c), cv_line(cv, x0, y1 - c, x0 + c, y1), cv_line(cv, x1 - c, y1, x1, y1 - c);
                }
            }
        if (k == 4)                                     /* STARFIELD: the stars */
            for (j = 0; j < n; j++) {
                const int x = W / 2 + (int)lroundf(v[8 + 3 * j] * (W / 2 - 1)), y = Y0 + H / 2 + (int)lroundf(v[9 + 3 * j] * (H / 2)), z0 = (int)v[10 + 3 * j], z = W == 128 ? z0 : (z0 * W + 64) / 128;
                if (x >= 0 && x < W && y >= Y0 && y < Y0 + H)
                    cv_fill(cv, x, y, z, z);
            }
        if (k == 6)                                     /* BARS: 24 of 5 dots, BLOCKS in threes with a gap, SOLID, or MIRROR from the middle */
            for (j = 0; j < n; j++) {
                const int shape = (int)v[4], x = (2 + j * 5 + (j * 4) / 24) * W / 128, bw = 4 * W / 128, full = shape == 2 ? H / 2 : H, h = (int)lroundf(bclamp(v[8 + j], 0, 1) * full);
                int y;
                for (y = 0; y < h; y++)
                    if (shape == 1 || (fd_artfine.wv > 0 ? y * 51 / H : y) % 5 < 3) {
                        if (shape == 2)
                            cv_fill(cv, x, Y0 + H / 2 - 1 - y, bw, 1), cv_fill(cv, x, Y0 + H / 2 + y, bw, 1);
                        else
                            cv_fill(cv, x, Y0 + H - 1 - y, bw, 1);
                    }
            }
        return 1;
    }
    if (kind == IN_SCOPE) {
        if (!(v = x_scope_view(t, slot)))
            return 0;
        if (v[0] == 2) {                                /* XY: left against right, turned so a mono sound is a line straight up */
            const int r = H / 2, pt = W >= 256 ? 2 : 1;
            for (i = 0; i < 2 * FD_SCOPEW; i++) {
                const float a = v[4 + i], b = v[4 + 2 * FD_SCOPEW + i];
                const int x = W / 2 + (int)lroundf(bclamp((b - a) * 0.7071f, -1, 1) * r), y = Y0 + H / 2 - (int)lroundf(bclamp((a + b) * 0.7071f, -1, 1) * r);
                cv_fill(cv, x, y, pt, pt);
            }
        } else {
            const int two = v[0] == 1, half = two ? H / 4 : H / 2;
            int c;
            for (c = 0; c < (two ? 2 : 1); c++) {
                const int mid = two ? (c ? Y0 + 3 * H / 4 : Y0 + H / 4) : Y0 + H / 2;
                for (i = i0; i < i1; i++) {
                    const float *lo = v + 4 + c * 2 * FD_SCOPEW, *hi = lo + FD_SCOPEW;
                    const int s0 = i * FD_SCOPEW / W, s1e = (i + 1) * FD_SCOPEW / W, s1 = s1e > s0 ? s1e : s0 + 1;
                    float a = lo[s0], b = hi[s0];
                    for (int q = s0 + 1; q < s1 && q < FD_SCOPEW; q++)
                        a = fminf(a, lo[q]), b = fmaxf(b, hi[q]);
                    cv_line(cv, i, mid - (int)lroundf(bclamp(b, -1, 1) * half), i, mid - (int)lroundf(bclamp(a, -1, 1) * half));
                }
            }
        }
        return 1;
    }
    if (!(v = x_spectrum_view(t, slot, 32)))
        return 0;
    {
        const float top = v[1], bot = v[2], span = top - bot > 1 ? top - bot : 1;
        const int held = pl_vals(t, slot)[5] > 0.5f, bw = 3 * W / 128;
        for (i = 0; i < 32; i++) {
            const int x = i * 4 * W / 128, h = (int)lroundf(bclamp((v[6 + 32 + i] - bot) / span, 0, 1) * H), m = (int)lroundf(bclamp((v[6 + 64 + i] - bot) / span, 0, 1) * H);
            if (h > 0)
                cv_fill(cv, x, Y0 + H - h, bw, h);
            if (held && m > h)                          /* MAX: the peak held, a line over its bar */
                cv_fill(cv, x, Y0 + H - m, bw, W == 128 ? 1 : 2);
        }
        if (c_spm() >= 0) {                             /* the marker (10.8): its bar marked, its frequency and level large, on the other side */
            const int b = c_spm(), mx = (b * 4 + 1) * W / 128, right = b < 16;
            cv_fill(cv, mx, Y0, W == 128 ? 1 : 2, H);
            if (cv->g) {
                const float f = v[6 + b], db = v[6 + 32 + b];
                gfx *s = cv->g;
                char a[16], c[16];
                int bwm;
                if (f >= 1000) snprintf(a, sizeof a, "%.1fK", (double)(f / 1000)); else snprintf(a, sizeof a, "%.0fHZ", (double)f);
                snprintf(c, sizeof c, "%.0fDB", (double)db);
                bwm = (g_textw(a, 2) > g_textw(c, 2) ? g_textw(a, 2) : g_textw(c, 2)) + 4;
                g_fill(s, right ? 127 - bwm : 0, 13, bwm, 34, 0);
                g_text(s, right ? 127 - bwm + 2 : 2, 15, a, 1, 2);
                g_text(s, right ? 127 - bwm + 2 : 2, 31, c, 1, 2);
            }
        }
    }
    return 1;
}
/* a place's data and values: a track's effect (t 0..7), or a strip's place (FD_PT_STRIP: docs/M0-AUDIT.md 232) */
static const int16_t *pl_blob(int t, int slot) { return t >= FD_PT_STRIP(0) ? m_sx_blob(&P, t - FD_PT_STRIP(0), slot) : P.t[t & (FD_NT - 1)].iblob[slot & (FD_NINS - 1)]; }
static const float *pl_vals(int t, int slot) { return t >= FD_PT_STRIP(0) ? m_sx_vals(&P, t - FD_PT_STRIP(0), slot) : P.t[t & (FD_NT - 1)].insp[slot & (FD_NINS - 1)]; }
static int dv_basics_at(gfx *s, int t, int slot, int kind, int idx);
static int dv_basics(gfx *s, int t, int dv, int idx)
{
    const int slot = DV_INS_SLOT(dv);
    return dv_basics_at(s, t, slot, slot >= 0 ? P.t[t].ins[slot] : -1, idx);
}
static int dv_basics_at(gfx *s, int t, int slot, int kind, int idx)     /* (t a track, or a strip's FD_PT_STRIP and slot its place) */
{
    const float *v;
    int i;
    if ((idx != 0 && kind != IN_SCOPE) || (kind != IN_SCOPE && kind != IN_SPECTRUM && kind != IN_EQ8))
        return 0;                                       /* (SCOPE's picture on each of its pages: 10.11) */
    if (kind == IN_EQ8) {                               /* EQ 8's first page: the curve, the chosen band's dot marked, the others small (10.7) */
        const int16_t *B = pl_blob(t, slot);
        const int mode = B[E8_MODE], set = mode && B[E8_EDIT] ? 1 : 0, ch = B[E8_BAND] & 7;
        int prev = -1, k;
        if (!(v = x_eq8_view(t, slot, 128)))
            return 0;
        for (i = 0; i < 128; i += 2)
            g_fill(s, i, 38, 1, 1, 1);                  /* 0 dB, dotted */
        for (i = 0; i < 128; i++) {
            const int y = 38 - (int)lroundf(bclamp(v[4 + 128 + i], -18, 18) / 18.0f * 24.0f);
            const int a = prev < 0 ? y : (y < prev ? y : prev), b = prev < 0 ? y : (y > prev ? y : prev);
            g_fill(s, i, a, 1, b - a + 1, 1);
            prev = y;
        }
        for (k = 0; k < 8; k++) {
            const int b = set * 8 + k, ty = B[E8_B(b, E8_TYPE)], cut = ty <= E8T_LC48 || ty >= E8T_HC12 || ty == E8T_NOTCH;
            const float f = set ? 20.0f * powf(2.0f, (float)B[E8_B(b, E8_FREQ)] / 1200.0f) : 20.0f * powf(1000.0f, pl_vals(t, slot)[k]);
            const float g = cut ? 0 : (set ? (float)B[E8_B(b, E8_GAIN)] / 100.0f : -15.0f + 30.0f * pl_vals(t, slot)[8 + k]) * (float)B[E8_SCALE] / 100.0f;
            const int x = (int)lroundf(log10f(f / 20.0f) / 3.0f * 127.0f), y = 38 - (int)lroundf(bclamp(g, -18, 18) / 18.0f * 24.0f);
            if (!B[E8_B(b, E8_ON)])
                continue;
            if (k == ch) {                              /* the chosen: a box round its dot, its number beside it */
                char nb[4];
                g_fill(s, x - 3, y - 3, 7, 7, 0), g_rect(s, x - 3, y - 3, 7, 7, 1), g_fill(s, x - 1, y - 1, 3, 3, 1);
                snprintf(nb, sizeof nb, "%d", k + 1);
                g_text(s, x + 5 > 120 ? x - 10 : x + 5, y - 10 < 13 ? y + 4 : y - 10, nb, 1, 1);
            } else
                g_fill(s, x - 1, y - 1, 3, 3, 1);
        }
        return 1;
    }
    {
        sc_cv cv = { s, 0, 0, 0, 0 };
        return sc_paint(&cv, t, slot, kind, 128, 51, 13);
    }
}
/* the same picture for the FM-1's well (core/fm1.c), on every page of the device: EQ 8's whole curve, SCOPE's and
 * SPECTRUM's art (the owner, 13 December 2026: the whole EQ while its values are turned). 0: the device has none */
/* the FM-1's VIEW (docs/M0-AUDIT.md 186): SCOPE's or SPECTRUM's picture drawn at the FM-1's own size, the Move's shape
 * kept (its full height; the middle of it across), into n by n dots of 0 and 1. 0: no picture */
int c_fm1_view_pic(uint8_t *bits, int n, int t, int dv)
{
    const int slot = DV_INS_SLOT(dv), kind = slot >= 0 ? P.t[t].ins[slot] : -1;
    if (kind != IN_SCOPE && kind != IN_SPECTRUM)
        return 0;
    const int W = (n * 128 + 25) / 51, c0 = (W - n) / 2;
    sc_cv cv = { 0, bits, n, n, c0 };
    memset(bits, 0, (size_t)n * n);
    fd_artfine.wv = 128, fd_artfine.hv = 51, fd_artfine.c0 = c0, fd_artfine.c1 = c0 + n;
    const int ok = sc_paint(&cv, t, slot, kind, W, n, 0);
    memset(&fd_artfine, 0, sizeof fd_artfine);
    return ok;
}
int c_fm1_dev_pic(gfx *s, int t, int dv)
{
    g_clear(s);
    return dv_basics(s, t, dv, 0);
}
int c_fm1_sx_pic(gfx *s, int st, int box)
{
    g_clear(s);
    if (box < 1 || box > m_sx_n(&P, st))                /* (an effect's box: a modulator, the SEQ, the MIX have none) */
        return 0;
    return dv_basics_at(s, FD_PT_STRIP(st), box - 1, m_sx_kind(&P, st, box - 1), 0);     /* the picture the Move draws on its first page (232) */
}
static void steps_row(gfx *s, int y);
/* The page whole. steps: the sequencer's page has the steps along the bottom where another device has its knobs */
static void dv_page(gfx *s, int t, const fd_dev *d, int steps)
{
    const fd_page *pg = c_page(0);
    const int idx = pg ? (int)(pg - d->page) : 0;
    if (C.indev[t] && !C.trig_view && DV_INS_SLOT(C.dev[t]) >= 0 && P.t[t].ins[DV_INS_SLOT(C.dev[t])] == IN_SCOPE) {
        sc_cv cv = { s, 0, 0, 0, 0 };                   /* inside SCOPE: the picture on the whole screen; the header over it for a moment after a page change
                                                           or a touch of the wheel (docs/mockups/move-screen 9) */
        sc_paint(&cv, t, DV_INS_SLOT(C.dev[t]), IN_SCOPE, GW, GH, 0);
        if (C.now < C.schead_until)
            head_over(s, t);
        return;
    }
    dv_header(s, d, !C.indev[t] && !C.trig_view ? 0 : pg && idx >= 0 && idx < d->npage ? page_title(t, d, idx) : "", idx);
    if (steps) {
        icons_named(s, 9, 21);
        steps_row(s, 53);
    } else if (dv_hero(s))
        dv_strip(s);
    else if (c_qt_rec(t)) {                             /* QUARTET recording: the sequence's number and how many steps it has (9.17) */
        const int si = c_qt_seqi(t), n = P.t[t].qfresh >> si & 1 ? 0 : P.t[t].qlen[si];
        char a[32], b[32];
        snprintf(a, sizeof a, "B%d SEQ %d", si / 4 + 1, si % 4 + 1);
        snprintf(b, sizeof b, "%d STEP%s", n, n == 1 ? "" : "S");
        g_textc(s, 64, 18, a, 1, 2);
        g_textc(s, 64, 38, b, 1, 2);
    } else if (!bk_page(s, t, idx) && !rx_page(s, t, idx) && !dv_basics(s, t, C.dev[t], idx))
        dv_icons(s);
}
/* a value in the small face at twice its size, ending at `right` if right > 0, else beginning at x: whole if it fits
 * `room` dots, else its number large with its unit under it, else small */
static int dv_split;                                    /* the unit on its own line under the number, always (a step's LENGTH, 253) */
static void dv_value(gfx *s, int x, int right, int y, int room, const char *num, const char *unit)
{
    char b[28];
    snprintf(b, sizeof b, "%s%s", num, unit);
    if (g_tinyw(b, 2) <= room && !(dv_split && unit[0] && g_tinyw(num, 2) <= room))
        g_tiny(s, right > 0 ? right - g_tinyw(b, 2) : x, y, b, 1, 2);
    else if (unit[0] && g_tinyw(num, 2) <= room) {
        g_tiny(s, right > 0 ? right - g_tinyw(num, 2) : x, y, num, 1, 2);
        g_tiny(s, right > 0 ? right - g_tinyw(unit, 1) : x, y + 12, unit, 1, 1);
    } else
        g_tiny(s, right > 0 ? right - g_tinyw(b, 1) : x, y + 3, b, 1, 1);
}
/* how far a value is along its way, as a bar: a box a choice for one of four or fewer, from the middle for one that
 * goes both ways */
static void dv_bar(gfx *s, int x, int y, int w, int h, const fd_param *p, float v, float raw)
{
    const int n = p->kind == K_TOGGLE ? 2 : p->kind == K_CHOICE ? (int)p->max + 1 : 0;
    int i;
    if (n >= 2 && n <= 4) {
        const int seg = (w - (n - 1) * 3) / n;
        for (i = 0; i < n; i++) {
            if (i == (int)lroundf(raw)) g_fill(s, x + i * (seg + 3), y, seg, h, 1);
            else g_rect(s, x + i * (seg + 3), y, seg, h, 1);
        }
        return;
    }
    g_rect(s, x, y, w, h, 1);
    if (p->curve == CV_BI || p->unit == U_PAN || (p->kind == K_INT && p->min < 0 && p->max > 0)) {
        const int mid = x + w / 2, dx = (int)lroundf((v - 0.5f) * (float)(w - 4));
        g_vl(s, mid, y - 1, h + 2, 1);
        if (dx > 0) g_fill(s, mid, y + 2, dx, h - 4, 1);
        else if (dx < 0) g_fill(s, mid + dx, y + 2, -dx, h - 4, 1);
    } else
        g_fill(s, x + 2, y + 2, (int)lroundf(v * (float)(w - 4)), h - 4, 1);
}
/* a knob as an arc, for a value that has no picture of its own: a dotted track, the part turned solid, a hand */
static void dv_arc(gfx *s, int cx, int cy, int r, float v, int both)
{
    const float a0 = TAU * 0.375f, sweep = TAU * 0.75f, lo = both ? (v < 0.5f ? v : 0.5f) : 0, hi = both ? (v > 0.5f ? v : 0.5f) : v;
    int i;
    for (i = 0; i <= 56; i++) {
        const float f = (float)i / 56.0f, a = a0 + f * sweep;
        if ((i & 3) == 0)
            g_set(s, cx + (int)lroundf(cosf(a) * (float)r), cy + (int)lroundf(sinf(a) * (float)r), 1);
        if (f >= lo && f <= hi) {
            g_set(s, cx + (int)lroundf(cosf(a) * (float)r), cy + (int)lroundf(sinf(a) * (float)r), 1);
            g_set(s, cx + (int)lroundf(cosf(a) * (float)(r - 1)), cy + (int)lroundf(sinf(a) * (float)(r - 1)), 1);
        }
    }
    g_line(s, cx, cy, cx + (int)lroundf(cosf(a0 + v * sweep) * (float)(r - 2)), cy + (int)lroundf(sinf(a0 + v * sweep) * (float)(r - 2)), 1);
}
/* A knob touched or turned: the whole screen is its. Its name on a banner with which knob it is; the picture it
 * belongs to with its own part marked, its value large beside it and a bar of how far along it is; or, for a value
 * with no such picture, its own pictogram large (an arc where it has none) */
static int dv_focus(gfx *s)
{
    fd_target g;
    char num[16], unit[8], sp[64], kt[4];
    const char *idle;
    float raw, v;
    int i, b, held;
    if (!c_target(C.pop_enc, &g))
        return 0;
    raw = c_target_get(&g), v = dv_clamp(par_norm(g.p, raw), 0, 1);
    par_text(g.p, raw, num, unit, sp);
    dv_split = g.p->unit == U_LEN;                      /* a step's LENGTH: always two decimals, STEPS under it (the owner, 253) */
    if (dv_split)
        snprintf(num, sizeof num, "%.2f", (double)raw / FD_SUB);
    if (c_ev_range(&g, raw, num, sp))
        unit[0] = 0;
    c_tone_pair(&g, num, sp);
    c_route_text(&g, num, sp);
    if (!g.trig && !C.mapv && g.dv == DV_SOUND && c_brackish(g.track)) {      /* BRACKISH: a picture in place of the card (760) */
        bk_focus(s, &g, raw, num, unit);
        return 1;
    }
    if (!g.trig && !C.mapv && g.dv == DV_SOUND && c_radio(g.track)) {         /* .. and BAD RECEPTION (808) */
        rx_focus(s, &g, raw, num, unit);
        return 1;
    }
    g_fill(s, 0, 0, GW, 9, 1);
    {
        int hs[16];
        char lb[48];
        const int nh = c_held_steps(hs);
        if (nh == 1 && g.trig && c_lo() < FD_NT && c_laning(g.track)) {     /* LANES, a step held: whose value it is, the step and the pad, or the step alone (docs/mockups/lanes-move 3, 4; never a return's step, BETA-18-REVIEW C7, 295) */
            const int pad = P.t[g.track].pad_sel & (FD_NPAD - 1);
            if ((g.p->id == TG_RATCH || g.p->id == TG_CHANCE || g.p->id == TG_COND) && m_pad_note(c_clip(), hs[0], pad) >= 0)
                snprintf(lb, sizeof lb, "STEP %d %.10s %s", hs[0] % 16 + 1, c_pad_name(g.track, pad), c_par_label(&g));
            else
                snprintf(lb, sizeof lb, "STEP %d %s", hs[0] % 16 + 1, c_par_label(&g));
            i = g_tiny(s, 3, 2, lb, 0, 1);
        } else
            i = g_tiny(s, 3, 2, c_par_label(&g), 0, 1);
    }
    if (C.pop_enc == ENC_OCT) kt[0] = 0;                /* (Plus and Minus moved it: no knob to name) */
    else snprintf(kt, sizeof kt, "K%d", (C.pop_enc & 7) + 1);
    g_tiny(s, GW - g_tinyw(kt, 1) - 3, 2, kt, 0, 1);
    idle = c_idle(&g, 0);
    if (idle) {                                         /* it does nothing as things stand: why, in a dark box on the banner */
        const int iw = g_tinyw(idle, 1), ix = GW - g_tinyw(kt, 1) - 3 - 5 - iw;
        if (ix - 2 > i) {
            g_fill(s, ix - 2, 1, iw + 4, 7, 0);
            g_tiny(s, ix, 2, idle, 1, 1);
        }
    }
    b = g.trig ? BL_NONE : dv_block_of(&g);
    held = c_mac_held(&g);
    if (DV_MFX_SLOT(g.dv) >= 0 && P.t[g.track].mfx[DV_MFX_SLOT(g.dv)] == MZ_HSCOPE && (g.p->id == 0 || g.p->id == 3)) {
        hs_card(s, &g, raw, num, sizeof num);           /* HARMONOSCOPE's FORMAT and HISTORY: the chord, as that value shows it */
        dv_value(s, 68, 0, 17, 58, num, g.p->id == 3 ? "" : unit);
        dv_bar(s, 68, 37, 58, 9, g.p, v, raw);
    } else if (b) {
        sc_block(s, b, 2, 12, b == BL_OSC || b == BL_LFO ? 72 : 74, held >= 0 ? 35 : 39, &g, g.p->picto);
        dv_value(s, 0, 126, 18, 46, num, unit);
        dv_bar(s, 80, 38, 46, 8, g.p, v, raw);
    } else if (g.p->picto != PIC_BAR) {                 /* its own pictogram, each dot doubled */
        static gfx tmp;
        int x, y;
        g_clear(&tmp);
        env_said(&g);
        fd_icon(&tmp, g.p->picto, 0, 0, 30, 15, picto_live(&g, C.pop_enc, v), raw, anim_ph(), g.track);
        fd_icon_env(-1, 0);
        for (y = 0; y < 16; y++)
            for (x = 0; x < 31; x++)
                if (g_get(&tmp, x, y))
                    g_fill(s, 2 + 2 * x, 16 + 2 * y, 2, 2, 1);
        if (g.p->picto == PIC_LEVEL)                    /* the level's wedge says how far along it is: no bar as well */
            dv_value(s, 68, 0, 25, 58, num, unit);
        else {
            dv_value(s, 68, 0, 17, 58, num, unit);
            dv_bar(s, 68, 37, 58, 9, g.p, v, raw);
        }
    } else {
        dv_arc(s, 24, 32, 16, v, g.p->curve == CV_BI || g.p->unit == U_PAN);
        dv_value(s, 48, 0, 17, 78, num, unit);
        dv_bar(s, 48, 37, 76, 9, g.p, v, raw);
    }
    if (idle)                                           /* .. and all it shows greyed */
        dv_grey(s, 0, 11, GW, 42);
    if (idle && g.dv == DV_PADS && g_tinyw(idle, 1) > GW - i - 20) {      /* (a reason too long for the banner: whole, under them, on two lines: 793) */
        const char *cut = idle + strlen(idle) / 2 - 1;
        char one[24];
        while (*cut && *cut != ' ')
            cut++;
        snprintf(one, sizeof one, "%.*s", (int)(cut - idle), idle);
        g_fill(s, 0, 47, GW, 17, 0);
        g_textc(s, 64, 47, one, 1, 1);
        g_textc(s, 64, 56, *cut ? cut + 1 : "", 1, 1);
    }
    if (held >= 0) {                                    /* a macro holds it: in place of its number and bar, MACRO and how far the macro stands, and the macro's name
                                                           (docs/mockups/move-screen 14). A picture wider than the arc keeps its width, and these stand beside it */
        const int x = b ? 80 : g.p->picto != PIC_BAR ? 68 : 50, w = 124 - x;
        char mb[12], nm[16];
        const fd_mm *own = m_mm(&P, c_tgt_owner(&g));  /* (a return's macro: its own name and place, never the hidden track's: BETA-18-REVIEW B8, 295) */
        const char *n = mm_mac_name(own, held, mb);
        g_fill(s, x - (x == 50 ? 2 : 3), 10, GW - x + 3, 54, 0);
        g_fill(s, 0, 48, GW, 16, 0);
        g_text(s, x, 14, "MACRO", 1, 1);
        g_rect(s, x, 26, w, 9, 1);
        g_fill(s, x + 2, 28, (int)lroundf(dv_clamp(own->mac[held], 0, 1) * (float)(w - 4)), 5, 1);
        if (strlen(n) > 10) lab_fit_to(nm, sizeof nm, n, 10);
        else snprintf(nm, sizeof nm, "%s", n);
        g_text(s, 4, 49, nm, 1, 2);
    }
    return 1;                                           /* (no row of eight marks: the banner's K1 to K8 says which knob, docs/mockups/move-screen 1) */
}

/* MULTI's front item (docs/M0-AUDIT.md 101): the keys, a column a key from the lowest note to the highest. A key that
 * plays a recording has a short bar; one sounding now, a tall one, three columns wide so that it is seen. The C's are
 * marked under them. While an instrument is read, a bar fills as its recordings come in. Under it, its name */
static void draw_multi(gfx *s)
{
    const int t = C.trk;
    const mu_info *in = mu_about(t);
    uint8_t keys[16];
    char nm[16];
    int k;
    if (in->state == MU_LOADING) {
        const int w = in->nsmp > 0 ? 120 * in->done / in->nsmp : 0;
        g_rect(s, 2, 18, 124, 12, 1);
        g_fill(s, 4, 20, w < 0 ? 0 : w > 120 ? 120 : w, 8, 1);
        page_name(s, "LOADING", IN_Y);
        corner(s);
        return;
    }
    if (in->state != MU_READY) {
        g_hl(s, 2, 30, 124, 1);
        page_name(s, in->state == MU_FAILED ? "NOT READ" : "NO INSTR", IN_Y);
        corner(s);
        return;
    }
    mu_sounding(t, keys);
    {   /* the octaves the instrument has anything in, across the whole screen */
        const int lo = in->lokey <= in->hikey ? in->lokey / 12 * 12 : 36, hi = in->lokey <= in->hikey ? (in->hikey / 12 + 1) * 12 : 84, span = hi - lo;
        const int kw = 128 / span > 0 ? 128 / span : 1;
        g_hl(s, 0, 31, 128, 1);
        for (k = lo; k <= hi; k++) {
            const int x = (k - lo) * 128 / span;
            if (k % 12 == 0)
                g_vl(s, x < 128 ? x : 127, 33, k == 60 ? 4 : 2, 1);     /* the C's; middle C longer */
            if (k < hi && mu_key_plays(t, k))
                g_fill(s, x, 23, (k + 1 - lo) * 128 / span - x - (kw > 3), 8, 1);        /* (a band; with room, a gap between keys) */
        }
        for (k = lo; k < hi; k++)
            if (keys[k >> 3] >> (k & 7) & 1) {
                const int x = (k - lo) * 128 / span, w = kw < 3 ? 3 : kw;
                g_fill(s, x - (w - kw) / 2 < 0 ? 0 : x - (w - kw) / 2, 8, w, 23, 1);
            }
    }
    snprintf(nm, sizeof nm, "%.11s", in->name);
    for (k = 0; nm[k]; k++)
        nm[k] = (char)(nm[k] >= 'a' && nm[k] <= 'z' ? nm[k] - 32 : nm[k]);
    page_name(s, nm, IN_Y);
    corner(s);
}
/* ZONES' front item (docs/DEVICES-PLAN.md 4): its zones as blocks, keys across and velocity up, over the octaves
 * they cover. The chosen one is filled; one sounding now, drawn thick round. The C's are marked under them. Under
 * it, the chosen zone's sound */
static const char *zone_key_name(int n, char *b, int cap)
{
    static const char *const NN[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    snprintf(b, (size_t)cap, "%s%d", NN[(n & 127) % 12], (n & 127) / 12 - 1);
    return b;
}
static void draw_zones(gfx *s)
{
    const int t = C.trk;
    const fd_track *k = &P.t[t];
    const uint64_t on = mu_zone_sounding(t);
    char nm[16];
    int z, lo = 127, hi = 0, span, i;
    if (!k->nzone) {
        g_rect(s, 2, 8, 124, 24, 1);
        page_name(s, "NO ZONES", IN_Y);
        corner(s);
        return;
    }
    for (z = 0; z < k->nzone; z++) {
        lo = (int)k->zone[z][ZF_LO] < lo ? (int)k->zone[z][ZF_LO] : lo;
        hi = (int)k->zone[z][ZF_HI] > hi ? (int)k->zone[z][ZF_HI] : hi;
    }
    lo = lo / 12 * 12, hi = (hi / 12 + 1) * 12, span = hi - lo;
    g_hl(s, 0, 31, 128, 1);
    for (i = lo; i <= hi; i += 12) {
        const int x = (i - lo) * 128 / span;
        g_vl(s, x < 128 ? x : 127, 33, i == 60 ? 4 : 2, 1);     /* the C's; middle C longer */
    }
    for (i = 0; i < 2; i++)                             /* the others first, the chosen one over them */
        for (z = 0; z < k->nzone; z++) {
            const float *q = k->zone[z];
            const int x0 = ((int)q[ZF_LO] - lo) * 128 / span, x1 = ((int)q[ZF_HI] + 1 - lo) * 128 / span;
            const int y1 = 30 - ((int)q[ZF_VLO] - 1) * 22 / 126, y0 = 30 - ((int)q[ZF_VHI] - 1) * 22 / 126;
            const int w = x1 - x0 < 2 ? 2 : x1 - x0, h = y1 - y0 + 1 < 2 ? 2 : y1 - y0 + 1;
            if ((z == k->zsel) != i)
                continue;
            if (z == k->zsel) g_fill(s, x0, y0, w, h, 1);
            else g_rect(s, x0, y0, w, h, 1);
            if (on >> z & 1)
                g_rect(s, x0 - 1 < 0 ? 0 : x0 - 1, y0 - 1 < 8 ? 8 : y0 - 1, w + 2, h + 2, 1), g_rect(s, x0 - 2 < 0 ? 0 : x0 - 2, y0 - 2 < 8 ? 8 : y0 - 2, w + 4, h + 4, 1);
        }
    { char zn[40]; snprintf(nm, sizeof nm, "%.11s", c_zone_name(t, k->zsel, zn, sizeof zn)); }
    for (i = 0; nm[i]; i++)
        nm[i] = (char)(nm[i] >= 'a' && nm[i] <= 'z' ? nm[i] - 32 : nm[i]);
    page_name(s, nm, IN_Y);
    corner(s);
}
/* FM TONE's front item (docs/M0-AUDIT.md 102): its algorithm. The four operators stand in a row, B2 B1 A C; a line
 * over two of them: the one it leaves shapes the one it comes down on; a filled operator is one that is heard, and a
 * loop on a corner is the one that feeds itself. Under it, what the sound is called. */
static void tone_name(int t, char *out, int cap);
/* ELASTICAT's front item (docs/M0-AUDIT.md 103): the sound it reads, across the screen. The stretch it plays stands
 * between two posts, and what lies outside it is drawn thin; a slice machine has a tick at each slice; a bar moves
 * where it reads, one for each slice sounding. Under it, the sound's name. */
/* does the place its SAMPLE value names hold a sound? (past the first, the starter sound is nothing: elasti.h) */
static int el_holds(int t)
{
    const int w = el_place(P.t[t].synth);
    return d_sample_data(t, w) && (w == 0 || strcmp(P.t[t].slot[w].path, "builtin:16"));
}
static void draw_elasti(gfx *s)
{
    const int t = C.trk;
    const fd_track *k = &P.t[t];
    const int mach = (int)lroundf(k->synth[EL_MACH]);
    float v[EL_VIEW];
    int i, a, b;
    if (!el_holds(t)) {
        g_hl(s, 2, 25, 124, 1);
        page_name(s, "NO SOUND", IN_Y);
        corner(s);
        return;
    }
    {   /* the stretch: the range, and the loop inside it */
        const float rs = k->synth[EL_RSTART], re = k->synth[EL_REND], ls = k->synth[EL_START], le = k->synth[EL_END];
        const float lo = rs + (re - rs) * ls, hi = rs + (re - rs) * le;
        a = 2 + (int)lroundf((lo < hi ? lo : hi) * 123), b = 2 + (int)lroundf((lo < hi ? hi : lo) * 123);
    }
    for (i = 0; i < 124; i++) {
        const int x = 2 + i, h = (int)(d_sample_peak(t, el_place(k->synth), i, 124) * 16);
        if (x >= a && x <= b)
            g_vl(s, x, 25 - h, h * 2 + 1, 1);
        else if (i & 1)
            g_vl(s, x, 25 - h / 2, h + 1, 1);
    }
    g_vl(s, a, 7, 37, 1), g_vl(s, b, 7, 37, 1);
    g_hl(s, a, 7, 3, 1), g_hl(s, b - 2, 7, 3, 1), g_hl(s, a, 43, 3, 1), g_hl(s, b - 2, 43, 3, 1);
    if (mach == ELM_SLICE || mach == ELM_POLY) {
        const int n = (int)lroundf(k->synth[EL_SCOUNT]);
        /* a line at each slice, where it is: where the hand put it (docs/M0-AUDIT.md 116) or where the count does.
         * Dotted from top to bottom while they are few enough to tell apart; a foot for each always, tall if by hand */
        for (i = 1; i < n && n > 0; i++) {
            const int x = a + (int)lroundf((float)(b - a) * el_cut_at(k->cut, n, i)), hand = k->cut[i - 1] > 0;
            int y;
            if (n <= 16)
                for (y = 9; y < 41; y += 3)
                    g_inv(s, x, y, 1, 1);
            g_vl(s, x, hand ? 38 : 41, hand ? 6 : 3, 1);
            if (C.now < C.sline_until && i == C.sline)   /* the line the wheel is moving: whole */
                g_vl(s, x, 8, 35, 1);
        }
    }
    if (el_view(t, v) && v[0] > 0) {
        if (mach == ELM_SLICE || mach == ELM_POLY) {
            for (i = 0; i < 8; i++)
                if (v[5 + i] >= 0)
                    g_inv(s, 2 + (int)lroundf(v[5 + i] * 123), 8, 1, 35);
        } else
            g_inv(s, 2 + (int)lroundf(v[1] * 123), 8, 1, 35);
    }
    page_name(s, d_sample_name(t, el_place(k->synth)), IN_Y);
    corner(s);
}
/* STRUM's front item (docs/DEVICES-PLAN.md 5.4): six lines across, the low string at the bottom, each shaking as it
 * rings, dashed where the chord leaves it out; the chord's name large for a moment when it changes, then on the name
 * line with the capo */
static void draw_strum(gfx *s)
{
    static int was = -1;
    static uint32_t since;
    const int t = C.trk;
    const fd_track *k = &P.t[t];
    const int n = st_strings((int)lroundf(k->synth[ST_TUNING])), capo = (int)lroundf(k->synth[ST_CAPO]);
    float v[ST_VIEW];
    char nm[24];
    int i, x, chord;
    st_view(t, v);
    chord = (int)v[0] < 0 ? 0 : (int)v[0] % ST_NCHORD;
    if (chord != was)
        was = chord, since = C.now;
    for (i = 0; i < n; i++) {
        const float *o = v + 1 + ST_NS + i * ST_VSTR;
        const int y0 = 10 + (5 - i) * 6;
        if (o[0] >= 0 && o[2] > 0.002f) {               /* ringing: the string as it moves, as far as it rings */
            float pk = 1e-6f;
            int py = y0;
            for (x = 0; x < ST_VPTS; x++)
                pk = fabsf(o[4 + x]) > pk ? fabsf(o[4 + x]) : pk;
            for (x = 0; x < 126; x++) {
                const float u = (float)x / 125.0f * (float)(ST_VPTS - 1), f = u - floorf(u);
                const int a = (int)u, b = a + 1 < ST_VPTS ? a + 1 : a;
                const float y = (o[4 + a] + (o[4 + b] - o[4 + a]) * f) / pk * (o[2] * 12 > 2.5f ? 2.5f : o[2] * 12) * sinf(3.14159f * (float)x / 125.0f);
                const int yy = y0 + (int)lroundf(y);
                if (x) g_line(s, 1 + x, py, 2 + x, yy, 1);
                py = yy;
            }
        } else if (v[1 + i] < 0)
            g_dash(s, 2, y0, 127, y0, 2, 3, 1);
        else
            g_hl(s, 2, y0, 126, 1);
        if (i < 2)
            g_hl(s, 2, y0 + 1, 126, 1);
    }
    if (C.now - since < 1500u && C.now > 1500u) {       /* just changed: the name large */
        const int big = g_textw(ST_CHORD_NAME[chord], 3) + 8 <= 126, w = g_textw(ST_CHORD_NAME[chord], big ? 3 : 2) + 8;     /* (a long name, "A# M7B5", a size down: the box stays on the screen) */
        g_fill(s, 64 - w / 2, 12, w, 22, 0), g_rect(s, 64 - w / 2, 12, w, 22, 1);
        g_textc(s, 64, big ? 15 : 18, ST_CHORD_NAME[chord], 1, big ? 3 : 2);
    }
    page_name(s, ST_CHORD_NAME[chord], IN_Y);
    if (capo) {                                         /* the capo, small, at the line's end */
        snprintf(nm, sizeof nm, "CAPO %d", capo);
        g_text(s, 104 - g_textw(nm, 1), IN_Y + 5, nm, 1, 1);
    }
    corner(s);
}
/* ------------------------------------------------------------------ BRACKISH (docs/BRACKISH-SPEC.md 7, docs/M0-AUDIT.md 760)
 * The approved mockup's screens (docs/mockups/brackish/panels.js, moveScreen). A page: the tank at the left as it is now,
 * what the page is about at its right, the eight sliders under them */
#define BK_TUMBLE 420u                                  /* a die tumbles so long, in ms, .. */
#define BK_SHOWN 1500u                                  /* .. and what came up shows until then */
static double bk_secs(void) { return (double)C.now / 1000.0; }
static int bk_face(int count, uint32_t age) { return 1 + (count * 5 + (age < BK_TUMBLE ? (int)(age * 24u / 1000u) * 2 : 0)) % 6; }
static int bk_hop(int high, uint32_t age) { return age < BK_TUMBLE ? (int)lroundf((float)high * sinf(3.14159265f * (float)age / (float)BK_TUMBLE)) : 0; }
/* what steps have done, as it is seen: when the last did it (0: not since this track was shown), and how many times */
static uint32_t bk_did(int t, const float *v, int *count)
{
    static int trk = -1, n;
    static uint32_t at, id;
    if (trk != t || id != P.t[t].id_src || (int)v[BKV_DID] < n)
        trk = t, id = P.t[t].id_src, n = (int)v[BKV_DID], at = 0;
    else if ((int)v[BKV_DID] != n)
        n = (int)v[BKV_DID], at = C.now ? C.now : 1;
    *count = n;
    return at;
}
static int bk_locked(int t, int id)                     /* steps of the chosen clip lock that value; while steps are held, one of those does */
{
    const fd_clip *c = c_clip();
    int hs[16], n = c_held_steps(hs), i, j;
    for (i = 0; i < c->nl; i++) {
        if (c->l[i].inst != P.t[t].id_src || c->l[i].param != id)
            continue;
        for (j = 0; j < n && hs[j] != c->l[i].step; j++)
            ;
        if (!n || j < n)
            return 1;
    }
    return 0;
}
static void bk_sliders(gfx *s, int t)                   /* the eight sliders, a mark at each whose value steps lock in this clip */
{
    int i;
    dv_strip(s);
    for (i = 0; i < 8; i++) {
        fd_target g;
        if (c_target(i, &g) && bk_locked(t, g.p->id)) {
            const int cx = i * 16 + (i >= 4 ? 1 : 0) + 7, cap = 43 + 14 - (int)lroundf(dv_clamp(par_norm(g.p, c_target_get(&g)), 0, 1) * 14);
            g_fill(s, cx + 6, cap + 1, 2, 2, 1);
        }
    }
}
static int bk_page(gfx *s, int t, int idx)
{
    const float *v = c_bk_view(t), *T;
    int i, x, n;
    uint32_t at;
    if (!v || !c_brackish(t) || C.dev[t] != DV_SOUND || C.trig_view)
        return 0;
    T = v + BKV_WHOLE;
    at = bk_did(t, v, &n);
    bk_ink(s, v, 0, 9, 62, 33, idx == 2 ? 14 : 18, bk_secs());
    if (idx == 4) {                                     /* DICE: the die, which tumbles as a step throws it, and the number that came up, or what else the step did */
        static const char *const DID[] = { "", "NUDGE", "", "UNDO", "" };
        const uint32_t age = at ? C.now - at : 9999u;
        char b[8] = "";
        bk_die(s, 80, 9 - bk_hop(6, age), bk_face(n, age));
        if (age < BK_SHOWN && v[BKV_WHAT] != BKA_DICE) snprintf(b, sizeof b, "%s", DID[(int)v[BKV_WHAT] % 5]);
        else if (v[BKV_SIDE] > 0) snprintf(b, sizeof b, "%d", (int)v[BKV_SIDE] - 1);
        g_text(s, 96 - (g_textw(b, 2) >> 1), 45, b, 1, 2);
    } else if (idx == 2) {                              /* MOTION: one movement, where the stones land and where it is now */
        const float *m = T + BK_VTANK;
        for (x = 66; x < 126; x += 2)
            g_set(s, x, 39, 1);
        for (i = 0; i < (int)m[0] && i < BK_VMARKS; i++) {
            const int h = (int)lroundf(m[2 + 2 * i] * 26) < 3 ? 3 : (int)lroundf(m[2 + 2 * i] * 26);
            g_fill(s, (int)lroundf(66 + m[1 + 2 * i] * 58), 39 - h, 2, h, 1);
        }
        if (T[BKT_A] != 0)
            g_vl(s, (int)lroundf(66 + T[BKT_P] * 59), 11, 30, 1);
    } else if (idx == 3) {                              /* LIFE: the eight tanks, how loud each is, and a dot over one where a creature knocks */
        for (i = 0; i < BK_NT; i++) {
            const float *b = v + BKV_TANKS + i * BK_VBRIEF;
            const int h = (int)lroundf(fminf(1, b[2] * 1.6f) * 22);
            int y;
            x = 66 + i * 15 / 2;
            g_hl(s, x, 39, 6, 1);
            for (y = 0; y < h; y += 2)
                g_hl(s, x, 37 - y, 6, 1);
            if (b[5] < 0.15f)
                g_fill(s, x + 1, 12, 2, 2, 1);
        }
    } else {                                            /* TANK: its eight modes, as high as they ring. WATER: as the ear hears them, a dot where each would be without it */
        float r[8], g[8];
        bk_modes(T[BKT_SHAPE], r, g);
        for (i = 0; i < 8; i++) {
            const float dry = g[i] * fminf(1, 0.25f + T[BKT_LOUD] * 2), deep = 1 / sqrtf(1 + powf(261.6f * r[i] / T[BKT_FC], 4));
            const int h = (int)lroundf(28 * dry * (idx ? deep : 1));
            x = (int)lroundf(66 + fminf(1, log2f(r[i]) / log2f(9)) * 57);
            g_fill(s, x, 40 - (h < 1 ? 1 : h), 3, h < 1 ? 1 : h, 1);
            if (idx)
                g_set(s, x + 1, 40 - (int)lroundf(28 * dry), 1);
        }
        for (x = 66; x < 126; x += 3)
            g_set(s, x, 41, 1);
    }
    bk_sliders(s, t);
    return 1;
}
/* a strip lit across the screen with a word in it, dark: 15 high at the top, 16 at the bottom */
static void bk_name(gfx *s, const char *w)
{
    g_fill(s, 0, 0, GW, 15, 1);
    g_text(s, 2, 1, w, 0, 2);
}
static void bk_under(gfx *s, const char *w)
{
    const int k = g_textw(w, 2) > GW - 4 ? 1 : 2;
    g_fill(s, 0, 48, GW, 16, 1);
    g_textc(s, 64, k == 2 ? 49 : 53, w, 0, k);
}
/* the tank across the screen between the two strips; id 0 and over: with that value of it as v has it, a step's own while one is held */
static void bk_wide(gfx *s, int t, int id, float to)
{
    static const int8_t AT[BK_NP] = { [BK_SHAPE] = BKT_SHAPE + 1, [BK_WATER] = BKT_WATER + 1, [BK_LIQUID] = BKT_LIQUID + 1, [BK_MATERIAL] = BKT_MATERIAL + 1, [BK_CREATURE] = BKT_CREATURE + 1, [BK_HEAT] = BKT_HEAT + 1,
                                      [BK_CRACK] = BKT_CRACK + 1, [BK_EARX] = BKT_EARX + 1, [BK_EARY] = BKT_EARY + 1, [BK_STONES] = BKT_STONES + 1 };
    static float w[BK_VIEW];
    const float *v = c_bk_view(t);
    if (!v)
        return;
    memcpy(w, v, sizeof w);
    if (id >= 0 && id < BK_NP && AT[id])
        w[BKV_WHOLE + AT[id] - 1] = to;
    bk_ink(s, w, 0, 16, 128, 31, 17, bk_secs());
}
/* the banner of a knob touched: its name; dark: why it does nothing, or 0, in a dark box, as on any card (762); and a diamond where steps lock it */
static void bk_banner(gfx *s, const fd_target *g, const char *dark, int lock)
{
    char b[12];
    snprintf(b, sizeof b, "%.10s", c_par_label(g));
    bk_name(s, b);
    if (dark) {
        const int iw = g_tinyw(dark, 1), ix = GW - (lock ? 13 : 5) - iw;
        g_fill(s, ix - 2, 4, iw + 4, 7, 0);
        g_tiny(s, ix, 5, dark, 1, 1);
    }
    if (lock) {
        static const uint8_t DIAMOND[5] = { 4, 14, 31, 14, 4 };
        int i, j;
        for (j = 0; j < 5; j++)
            for (i = 0; i < 5; i++)
                if (DIAMOND[j] >> i & 1)
                    g_set(s, 120 + i, 5 + j, 0);
    }
}
/* a knob touched or turned: its name, the tank as the value changes it, the value. CREATURE is the creature, as large as
 * the screen lets it be; ON HIT a die, a die that shakes, or an arrow back */
static void bk_focus(gfx *s, const fd_target *g, float raw, const char *num, const char *unit)
{
    char b[28];
    const int id = g->p->id, k = (int)lroundf(raw), lock = bk_locked(g->track, id);
    const char *idle = c_idle(g, 0);
    bk_banner(s, g, idle, lock);
    if (id == BK_ONHIT && k > 0) {
        if (k == BKA_UNDO) bk_back(s, 48, 16);
        else bk_die(s, 48, 14, k == BKA_DICE ? 5 : 3);
        if (k == BKA_NUDGE) {
            int d;
            for (d = -1; d <= 1; d += 2)
                g_fill(s, 64 + d * 18 - (d < 0 ? 2 : 0), 25, 2, 12, 1), g_fill(s, 64 + d * 23 - (d < 0 ? 2 : 0), 21, 2, 20, 1);
        }
    } else if (id == BK_CREATURE && k > 0)
        bk_beast(s, k, 16, 31, bk_secs());
    else
        bk_wide(s, g->track, id, raw);
    if (idle)                                           /* .. and the picture greyed; the value stays to be read, for it is kept */
        dv_grey(s, 0, 15, GW, 33);
    snprintf(b, sizeof b, "%s%s", num, unit);
    bk_under(s, b);
}
/* DICE or NUDGE by hand: it tumbles, then what lives in the tank it made, or the tank and how it moves; a nudge says how many values went */
static int bk_card(gfx *s)
{
    const int t = C.bk_t;
    const uint32_t age = C.now - C.bk_at;
    const fd_dev *d;
    int k;
    char b[16];
    if (!C.bk_at || age >= BK_SHOWN || C.mode != MODE_NOTE || C.trk != t || !c_brackish(t) || !C.indev[t] || C.dev[t] != DV_SOUND || C.trig_view)
        return 0;
    bk_name(s, C.bk_act == BKA_DICE ? "DICE" : "NUDGE");
    if (age < BK_TUMBLE) {
        bk_die(s, 48 + ((int)(age * 24u / 1000u) % 2 ? 2 : -2), 24 - bk_hop(8, age), bk_face(C.bk_count, age));
        return 1;
    }
    d = c_dev_at(t, DV_SOUND);
    if (C.bk_act == BKA_NUDGE) {
        bk_wide(s, t, -1, 0);
        snprintf(b, sizeof b, "%d MOVED", C.bk_n);
    } else if ((k = (int)lroundf(P.t[t].synth[BK_CREATURE])) > 0) {
        bk_beast(s, k, 16, 31, bk_secs());
        snprintf(b, sizeof b, "%s", dev_param(d, BK_CREATURE)->choices[k]);
    } else {
        bk_wide(s, t, -1, 0);
        snprintf(b, sizeof b, "%s", dev_param(d, BK_MOTION)->choices[(int)lroundf(P.t[t].synth[BK_MOTION])]);
    }
    bk_under(s, b);
    return 1;
}
/* ------------------------------------------------------------------ BAD RECEPTION (docs/M0-AUDIT.md 808)
 * The approved mockup's screens (docs/mockups/bad-reception/views.js, moveScreen). A page: what it is about across the screen, the eight sliders under it. A
 * station held has the screen to itself: whose tune, and how well it is heard; two held, whose tune in whose beat */
static void rx_word(gfx *s, int x, int y, int w, const char *b)        /* a name as large as it fits in w, three times its size at the most */
{
    int k = 3;
    while (k > 1 && g_textw(b, k) > w)
        k--;
    if (k > 1) g_text(s, x, y + (k == 2 ? 4 : 0), b, 1, k);
    else g_fit(s, x, y + 7, w, b, 1, 1);
}
static int rx_page(gfx *s, int t, int idx)
{
    const float *v = c_rx_view(t);
    int held, k, n = 0, m, r, dead = -1;
    char b[8];
    if (!v || C.dev[t] != DV_SOUND || C.trig_view)
        return 0;
    held = (int)v[RXV_HELD], m = (int)v[RXV_M], r = (int)v[RXV_R];
    for (k = RX_NS - 1; k >= 0; k--)
        if (held >> k & 1) {
            if ((int)v[RXV_ST + k] >= RXS_SELF) dead = k;       /* (a gap: there is only static on it, and nothing of it is heard) */
            else n++;
        }
    if (!n && dead < 0) {
        rx_ink(s, v, idx, 10, v[RXV_A] < 0 ? "" : c_rx_station(t, (int)v[RXV_A]), bk_secs());
        bk_sliders(s, t);
        return 1;
    }
    g_fill(s, 0, 0, GW, 64, 0);
    if (!n) {                                           /* .. why, in the place of how well it is heard */
        const char *why = c_rx_gap(t, dead, 0);
        rx_word(s, 2, 2, 124, c_rx_station(t, dead));
        g_text(s, 2, 42, why ? why : "", 1, 2);
        return 1;
    }
    if (v[RXV_LOST] > 0 || m < 0 || !(held >> m & 1))   /* (its numbers are not of this moment yet) */
        for (m = r = -1, k = RX_NS - 1; k >= 0; k--)
            if (held >> k & 1 && (int)v[RXV_ST + k] < RXS_SELF) r = m, m = k;
    rx_word(s, 2, 2, n > 1 ? 92 : 124, c_rx_station(t, m));
    if (n > 1) {
        g_text(s, 98, 6, "TUNE", 1, 1), g_hl(s, 0, 31, GW, 1);
        rx_word(s, 2, 38, 92, c_rx_station(t, r < 0 ? m : r)), g_text(s, 98, 42, "BEAT", 1, 1);
        return 1;
    }
    k = (int)lroundf(v[RXV_Q] * 5), rx_ink_bars(s, 4, 60, k < 1 ? 1 : k);
    snprintf(b, sizeof b, "%d%%", (int)lroundf(v[RXV_Q] * 100)), g_text(s, 50, 42, b, 1, 3);
    return 1;
}
/* a knob touched or turned: its name, what its page is about, the value. HOW says it where another way than the one chosen is at work */
static void rx_focus(gfx *s, const fd_target *g, float raw, const char *num, const char *unit)
{
    const float *v = c_rx_view(g->track);
    const int id = g->p->id;
    const char *idle = c_idle(g, 0), *way;
    char b[28], w[56];
    (void)raw;
    if (id == RX_HOW && (way = c_rx_way(g->track, w, sizeof w))) snprintf(b, sizeof b, "%s NOW", way);
    else b[0] = 0;
    bk_banner(s, g, idle ? idle : b[0] ? b : 0, bk_locked(g->track, id));
    if (v)
        rx_ink(s, v, id / 8, 16, v[RXV_A] < 0 ? "" : c_rx_station(g->track, (int)v[RXV_A]), bk_secs());
    if (idle)                                           /* (the value stays to be read, for it is kept) */
        dv_grey(s, 0, 15, GW, 33);
    snprintf(b, sizeof b, "%s%s", num, unit);
    bk_under(s, b);
}
/* DICE or NUDGE by hand: it tumbles, then its universe's number, or how many values went. A full kept pad held: how long until another moment is put on it */
static int rx_card(gfx *s)
{
    const uint32_t held = C.now - C.rx_t, age = C.now - C.bk_at;
    const int t = C.trk;
    char b[16], num[12];
    if (C.mode != MODE_NOTE || !c_radio(t) || C.trig_view)
        return 0;
    if (C.rx_pad && C.rx_full && !C.rx_done && C.rx_trk == t && held >= FD_HOLD_MS) {
        c_rx_kept(t, C.rx_pad - 1, num, sizeof num), snprintf(b, sizeof b, "KEPT %d", C.rx_pad);
        bk_name(s, b);
        g_textc(s, 64, 24, num, 1, 2);
        g_rect(s, 4, 48, 120, 10, 1), g_fill(s, 6, 50, (int)(116u * (held - FD_HOLD_MS) / 1200u), 6, 1);
        return 1;
    }
    if (!C.bk_at || age >= BK_SHOWN || C.bk_t != t || !C.indev[t] || C.dev[t] != DV_SOUND)
        return 0;
    bk_name(s, C.bk_act == RXA_DICE ? "DICE" : "NUDGE");
    if (age < BK_TUMBLE) {
        bk_die(s, 48 + ((int)(age * 24u / 1000u) % 2 ? 2 : -2), 24 - bk_hop(8, age), bk_face(C.bk_count, age));
        return 1;
    }
    if (C.bk_act == RXA_DICE) {
        snprintf(b, sizeof b, "%d", C.bk_n);
        g_textc(s, 64, 18, b, 1, 4), g_textc(s, 64, 49, "UNIVERSE", 1, 2);
    } else {
        snprintf(b, sizeof b, "%d MOVED", C.bk_n);
        g_textc(s, 64, 32, b, 1, 2);
    }
    return 1;
}
/* EVIL GENIUS's OWN, on its PAL page (docs/DEVICES-PLAN.md 5.5): its sixteen steps large, a bar each up or down from
 * the middle (a pitch by its semitones, two octaves the full height), the steps past LENGTH dotted, the LOOP step
 * flagged, the step held framed; all of it clear of the header (docs/mockups/move-screen 11) */
static void draw_ev_own(gfx *s, int t, int k)
{
    const fd_dev *d = c_dev(t);
    const int16_t *o = P.t[t].sblob + k * EV_OWNN;
    const int len = ev_own_len(o), loop = ev_own_loop(o), mid = 29;
    int i;
    for (i = 0; i < EV_OWNSTEPS; i++) {
        const int x = i * 8, hh = (int)lroundf((float)o[i] * 17.0f / 100.0f), top = hh > 0 ? mid - hh : mid, h = hh > 0 ? hh : -hh;
        if (i < len) {
            if (h) g_fill(s, x + 1, top, 6, h + 1, 1);
            else g_hl(s, x + 1, mid, 6, 1);
        } else {
            g_dots(s, x + 1, mid, 6, 2);
            if (h) g_rect(s, x + 1, top, 6, h + 1, 1);
        }
        if (i + 1 == loop && loop > 1) {                /* the loop's flag */
            g_vl(s, x, 8, 6, 1);
            g_fill(s, x + 1, 8, 3, 3, 1);
        }
        if (C.arp_down >> i & 1)
            g_rect(s, x, 9, 8, 40, 1);
    }
    if (len > 0 && len < EV_OWNSTEPS)
        g_vl(s, len * 8, 9, 40, 1);
    page_name(s, d->page[C.page[t][C.dev[t]]].name, IN_Y + 2);
}
/* EVIL GENIUS's front item (docs/DEVICES-PLAN.md 7.3), in one ink and with no words. At the left the brain in its jar on
 * the SID chip's computer, as EvilGenius for Move draws it (the same author's, MPL-2.0: evilgeniusmove/src/screens.c,
 * scr_intro) at three quarters of its size, three dots down for the page marks; at its right the two monitors, the wave
 * leaving the chip and the first modulator in use, a column a frame, with a light under them stepping with the beat;
 * along the bottom the room the page draws from the same numbers (core/evil.c ev_room): the girder, the lift at its
 * right, a platform a note, the agent (screens.c's agent()) and the bolt from under the computer with its burst. Alive
 * by the device itself, as EvilGenius's idle screen is (evilgenius/core/ui/ui_idle.c): the liquid boils by PAL's frame
 * clock (X2 and X4 boil faster), the spark between the electrodes and the one under its feet come and go (a beat each
 * while Play runs), and it laughs, its jaw shaking, on each beat while Play runs and while a note sounds */
#define EGX(x) (1 + ((x) - 33) * 3 / 4)                 /* a place of scr_intro's, at three quarters */
#define EG_Y0 8                                         /* how far down the jar and its screens stand, clear of the header (docs/mockups/move-screen 10) */
#define EGY(y) (3 + EG_Y0 + (y) * 3 / 4)
static void eg_disc(gfx *s, int cx, int cy, int rx, int ry, int v)       /* an ellipse, filled */
{
    int x, y;
    if (rx < 1 || ry < 1)
        return;
    for (y = -ry; y <= ry; y++)
        for (x = -rx; x <= rx; x++)
            if (x * x * ry * ry + y * y * rx * rx <= rx * rx * ry * ry)
                g_set(s, cx + x, cy + y, v);
}
static void eg_path(gfx *s, const int *p, int n)        /* a zigzag through scr_intro's points */
{
    int i;
    for (i = 0; i + 1 < n; i++)
        g_line(s, EGX(p[2 * i]), EGY(p[2 * i + 1]), EGX(p[2 * i + 2]), EGY(p[2 * i + 3]), 1);
}
static void eg_brain(gfx *s, int grow, int v)
{
    static const int lobes[7][3] = { {47, 19, 4}, {54, 13, 4}, {64, 11, 4}, {74, 13, 4}, {81, 19, 4}, {45, 26, 3}, {83, 26, 3} };
    int i;
    eg_disc(s, EGX(64), EGY(22), 16 + grow, 9 + grow, v);
    eg_disc(s, EGX(64), EGY(33), 11 + grow, 7 + grow, v);
    for (i = 0; i < 7; i++)
        eg_disc(s, EGX(lobes[i][0]), EGY(lobes[i][1]), lobes[i][2] + grow, lobes[i][2] + grow, v);
}
static uint32_t eg_ih(uint32_t a, uint32_t b)           /* ui_idle.c's ih */
{
    uint32_t h = a * 0x9E3779B1u ^ (b + 0x7F4A7C15u) * 0x85EBCA77u;
    h ^= h >> 15;
    h *= 0x2C1B3C6Du;
    h ^= h >> 12;
    return h;
}
/* the agent, x his middle, y the row under his feet (screens.c's agent(): A running, B standing, J in the air); left:
 * facing left; bone: caught by a bolt, him cut out of the flash */
static void eg_agent(gfx *s, int x, int y, int pose, int left, int bone)
{
    static const char *const A[10] = { "..##...", "..##...", "..###..", ".####.#", "#.##...", "..##...", "..###..",
                                       ".#..#..", "#....#.", "#....##" };
    static const char *const B[10] = { "..##...", "..##...", ".###...", "#.###..", "..##.#.", "..##...", "..##...",
                                       "..##...", ".##....", "..##..." };
    static const char *const J[8] = { "..##..#", "#.##.#.", ".####..", "..##...", "..##...", ".####..", "#....#.",
                                      "#......" };
    const char *const *r = pose == EVR_FLIP ? J : pose == EVR_RUN1 || pose == EVR_RUN3 ? A : B;
    const int n = pose == EVR_FLIP ? 8 : 10, top = y - n - (pose == EVR_FLIP);
    int i, j;
    if (bone)
        g_fill(s, x - 4, top - 1, 9, n + 2, 1);
    for (j = 0; j < n; j++)
        for (i = 0; r[j][i]; i++)
            if (r[j][i] == '#')
                g_set(s, left ? x + 3 - i : x - 3 + i, top + j, !bone);
}
/* the room along the bottom, from the view's numbers (EVV_ROOM): the girder at row 61, a note's platform up to 8 rows
 * over it, the agent's run 1..110 (his left), the lift's shaft at 119..126 */
static void eg_room(gfx *s, const float *v)
{
    const float *r = v + EVV_ROOM;
    const float fps = v[EVV_RUN + 1] > 0 ? v[EVV_RUN + 1] : 50, sec = v[EVV_RUN] / fps, u = fmodf(sec, 11.0f);
    const int F = 61, X0 = 1, X1 = 110, PH = 8, n = (int)r[8] < EVR_NP ? (int)r[8] : EVR_NP;
    int i, j, y;
#define EG_RX(a) (X0 + (int)lroundf((a) * (float)(X1 - X0)))
#define EG_RY(h) (F - (int)lroundf((h) * (float)PH))
    g_hl(s, 0, F, 118, 1);                              /* the girder */
    g_dots(s, 1, F + 1, 117, 2);
    g_hl(s, 0, F + 2, 118, 1);
    for (y = 43; y < 64; y += 2)                        /* the shaft, the lift riding it */
        g_set(s, 119, y, 1), g_set(s, 126, y, 1);
    y = 46 + (int)lroundf(6.0f * (1.0f - cosf(6.2831853f * 2.0f * u / 11.0f)));
    g_hl(s, 120, y, 6, 1), g_dots(s, 120, y + 1, 6, 2);
    for (i = 0; i < n; i++) {                           /* the notes of this bar: solid while it sounds; a chord's others thin lines under */
        const float *q = r + EVR_HEAD + i * EVR_PLAT;
        const int x0 = EG_RX(q[0]), w0 = EG_RX(q[1]) + 6 - x0, w = w0 < 4 ? 4 : w0, py = EG_RY(q[2]);
        for (j = 0; j < 3; j++)
            if (q[4 + j] >= 0)
                g_hl(s, x0, EG_RY(q[4 + j]), w < 5 ? w : 5, 1);
        g_hl(s, x0, py, w, 1);
        if (q[3] > 0)
            g_hl(s, x0, py + 1, w, 1);
        else
            g_dots(s, x0, py + 1, w, 2);
    }
    if (r[6] >= 0) {                                    /* a new note's bolt from under the computer, flickering, and its burst */
        const int f = (int)(r[6] * 30.0f), tx = EG_RX(r[7]) + 3;
        int bx0 = EGX(64), by0 = 47 + EG_Y0;
        for (i = 1; i <= 3; i++) {
            const int bx = EGX(64) + (tx - EGX(64)) * i / 3 + (i < 3 ? (int)(eg_ih((uint32_t)i, (uint32_t)v[2] * 7u + (uint32_t)f) % 7u) - 3 : 0);
            const int by = 47 + EG_Y0 + (F - 1 - 47 - EG_Y0) * i / 3;
            g_line(s, bx0, by0, bx, by, 1);
            bx0 = bx, by0 = by;
        }
        g_hl(s, tx - 3, F - 1, 7, 1);
        g_set(s, tx - 4, F - 3, 1), g_set(s, tx + 4, F - 3, 1), g_set(s, tx, F - 4, 1);
    }
    eg_agent(s, EG_RX(r[0]) + 3, EG_RY(r[1]) - (int)lroundf(r[2] * 10.0f), (int)r[3], r[4] > 0, r[5] > 0 && ((int)(sec * 30.0f) & 1));
#undef EG_RX
#undef EG_RY
}
static void draw_evil(gfx *s)
{
    static const int arc[] = { 45, 4, 50, 1, 55, 4, 60, 0, 64, 4, 68, 0, 73, 4, 78, 1, 83, 4 };
    static const int feet[] = { 38, 58, 44, 60, 50, 57, 56, 60, 62, 57, 68, 60, 74, 57, 80, 60, 86, 58 };
    static const int stars[6][2] = { {58, 3 + EG_Y0}, {79, 28 + EG_Y0}, {112, 4}, {124, 15}, {66, 34 + EG_Y0}, {121, 31} };      /* (those by the screens go down with them) */
    static const int lines[][4] = {                     /* the folds, the brows, the eyes shut with laughing */
        {64, 6, 64, 15}, {54, 8, 52, 11}, {52, 11, 55, 14}, {74, 8, 76, 11}, {76, 11, 73, 14}, {44, 17, 47, 20},
        {84, 17, 81, 20}, {59, 9, 60, 13}, {69, 9, 68, 13},
        {49, 15, 59, 18}, {49, 16, 59, 19}, {79, 15, 69, 18}, {79, 16, 69, 19},
        {51, 23, 54, 20}, {54, 20, 57, 20}, {57, 20, 60, 23}, {52, 23, 54, 21}, {57, 21, 59, 23},
        {68, 23, 71, 20}, {71, 20, 74, 20}, {74, 20, 77, 23}, {69, 23, 71, 21}, {74, 21, 76, 23} };
    static float v[EV_VIEW];
    const int t = C.trk;
    int i, x, y, k, sounding;
    float fps, sec, beat, frac;
    sounding = ev_view(t, v);
    fps = v[EVV_RUN + 1] > 0 ? v[EVV_RUN + 1] : 50, sec = v[EVV_RUN] / fps, beat = v[EVV_RUN + 2], frac = v[EVV_RUN + 3];
    {
        const int playing = beat >= 0, flick = playing ? (int)beat : (int)(sec * 6.0f), pal = (int)(v[EVV_RUN] / 50.0f * 12.0f) & 1;
        const int jaw = sounding || (playing && frac < 0.25f) ? 2 + 2 * pal : 0;
        /* the jar: its liquid a half tone with bubbles rising by the frame clock, its glass, its lid and electrodes */
        for (y = EGY(8); y < EGY(46); y += 2)
            for (x = EGX(38) + (y / 2 & 1) * 2; x < EGX(91); x += 4)
                g_set(s, x, y, 1);
        g_rect(s, EGX(36), EGY(7), EGX(92) - EGX(36), EGY(47) - EGY(7), 1);
        g_set(s, EGX(36), EGY(7), 0), g_set(s, EGX(92) - 1, EGY(7), 0);
        g_fill(s, EGX(50), EGY(4), EGX(78) - EGX(50), 2, 1), g_fill(s, EGX(56), EGY(2), EGX(72) - EGX(56), 2, 1);
        g_line(s, EGX(51), EGY(5), EGX(46), EGY(3), 1), g_line(s, EGX(77), EGY(5), EGX(82), EGY(3), 1);
        eg_disc(s, EGX(44), EGY(3), 1, 1, 1), eg_disc(s, EGX(84), EGY(3), 1, 1, 1);
        if (flick & 1)                                  /* the spark between the electrodes: there, gone */
            eg_path(s, arc, 9);
        for (i = 0; i < 4; i++) {                       /* a dot a frame at 50; twice and four times as fast at X2, X4 */
            const int by = EGY(44) - (int)(((uint32_t)v[1] / 4u + (uint32_t)i * 13u) % 34u) * 3 / 4;
            g_rect(s, EGX(i < 2 ? 39 + i * 3 : 85 + (i - 2) * 3), by, 2, 2, 1);
        }
        eg_brain(s, 1, 0);
        eg_brain(s, 0, 1);
        for (i = 0; i < (int)(sizeof lines / sizeof lines[0]); i++)
            g_line(s, EGX(lines[i][0]), EGY(lines[i][1]), EGX(lines[i][2]), EGY(lines[i][3]), 0);
        for (x = EGX(48); x <= EGX(80); x++) {          /* the grin, two rows of teeth; the jaw drops and shakes while it laughs */
            const int ox = 33 + (x - 1) * 4 / 3, d = (ox - 64) * (ox - 64);
            const int top = EGY(24 + 3 * (256 - d) / 256), bot = EGY(26 + (13 + jaw) * (256 - d) / 256);
            if (bot > top)
                g_fill(s, x, top, 1, bot - top + 1, 0);
            if (x >= EGX(51) && x <= EGX(77) && (x - EGX(51)) % 4 != 3) {
                g_fill(s, x, top + 1, 1, 2, 1);
                if (x >= EGX(55) && x <= EGX(73) && bot - top > 7)
                    g_fill(s, x, bot - 2, 1, 2, 1);
            }
        }
        /* the SID chip's computer: its lamps chasing, its pins, the spark under its feet coming and going */
        g_fill(s, EGX(33), EGY(47), EGX(95) - EGX(33), EGY(55) - EGY(47), 1);
        g_fill(s, EGX(37), EGY(49), EGX(63) - EGX(37), 3, 0), g_fill(s, EGX(66), EGY(49), EGX(80) - EGX(66), 3, 0), g_fill(s, EGX(83), EGY(49), EGX(91) - EGX(83), 3, 0);
        for (i = 0; i < 6; i++)
            if ((int)(sec * 7.0f) % 7 != i)
                g_fill(s, EGX(38 + i * 4), EGY(50), 2, 1, 1);
        g_fill(s, EGX(67), EGY(50), 4, 1, 1), g_fill(s, EGX(74), EGY(50), 4, 1, 1);
        if (sounding)
            g_fill(s, EGX(85), EGY(50), 3, 1, 1);
        for (i = 0; i < 7; i++)
            g_fill(s, EGX(37 + i * 9), EGY(55), 2, 3, 1);
        if (!(flick & 2))
            eg_path(s, feet, 9);
        /* the monitors: the wave leaving the chip; a modulator's frames; the beat stepping under them */
        for (k = 0; k < 2; k++) {
            const int mx = 52 + k * 30;
            g_rect(s, mx, 7 + EG_Y0, 24, 16, 1), g_rect(s, mx + 1, 8 + EG_Y0, 22, 14, 1);
            g_fill(s, mx + 10, 23 + EG_Y0, 4, 2, 1);
            if (playing)
                g_fill(s, mx + 2 + ((int)beat & 3) * 5, 26 + EG_Y0, 5, 1, 1);
        }
        {
            const float *w = v + EVV_WAV;
            float pk = 1e-4f;
            int py = 0;
            for (i = 0; i < EVV_WAVE; i++)
                pk = fabsf(w[i]) > pk ? fabsf(w[i]) : pk;
            for (i = 0; i < 18; i++) {
                const int yy = 15 + EG_Y0 + (int)lroundf(-w[i * (EVV_WAVE - 1) / 17] / pk * 4.0f);
                if (i) g_line(s, 54 + i, py, 55 + i, yy, 1);
                py = yy;
            }
        }
        for (k = 0; k < 3 && (int)lroundf(P.t[t].synth[EV_PAL(k, EVP_TO)]) == EVT_OFF; k++)
            ;
        if (k < 3) {
            const float *o = v + EVV_HEAD + k * EVV_MODN;
            const int now = o[0] < 0 ? 0 : (int)o[0], f0 = now < 9 ? 0 : now > EVV_FR - 18 ? EVV_FR - 18 : now - 9;
            for (i = 0; i < 18; i++) {
                const float yv = o[1] > 0 ? o[4 + f0 + i] / 24.0f : o[4 + f0 + i];
                const int yy = 15 + EG_Y0 - (int)lroundf((yv < -1 ? -1 : yv > 1 ? 1 : yv) * 5.0f);
                g_set(s, 85 + i, yy, 1);
                if (o[0] >= 0 && f0 + i == now)
                    g_vl(s, 85 + i, yy - 1, 3, 1);
            }
        } else
            g_dash(s, 85, 15 + EG_Y0, 102, 15 + EG_Y0, 1, 2, 1);
        for (i = 0; i < 6; i++)
            if ((int)(sec * 3.0f + (float)i) % 7 != 0)
                g_set(s, stars[i][0], stars[i][1], 1);
    }
    eg_room(s, v);
    corner(s);
}
static void tone_name(int t, char *out, int cap)
{
    int k;
    snprintf(out, (size_t)cap, "%s", P.t[t].dname[0] ? P.t[t].dname : tn_preset_name(P.t[t].preset));
    for (k = 0; out[k]; k++)
        out[k] = (char)toupper((unsigned char)out[k]);
}
static void draw_tone(gfx *s)
{
    static const char *const OP[4] = { "C", "A", "B1", "B2" };
    const int t = C.trk, algo = tn_raw(0, P.t[t].synth[0]);
    uint8_t mod[4];
    char nm[16];
    int fb = -1, ox = 0, oy = 0, i, m, lane = 0;
    tn_algo(algo, mod, &fb, &ox, &oy);
    for (i = 0; i < 4; i++) {
        const int x = 2 + (3 - i) * 32, heard = ((ox | oy) >> i) & 1;
        if (heard) g_fill(s, x, 23, 28, 18, 1);
        else g_rect(s, x, 23, 28, 18, 1);
        g_textc(s, x + 14, 25, OP[i], !heard, 2);
        if (i == fb) {                                  /* feeds itself: out of its top and back in */
            g_rect(s, x + 21, 18, 7, 6, 1);
        }
    }
    for (m = 3; m >= 0; m--)                            /* each line: from the one that shapes to the one shaped, the nearest pairs lowest */
        for (i = 0; i < 4; i++)
            if (i != m && ((mod[i] >> m) & 1)) {
                const int xa = 2 + (3 - m) * 32 + 9, xb = 2 + (3 - i) * 32 + 5 + (lane & 1) * 6, y = 19 - lane * 4 < 6 ? 6 : 19 - lane * 4;
                g_vl(s, xa, y, 23 - y, 1);
                g_hl(s, xa < xb ? xa : xb, y, (xa < xb ? xb - xa : xa - xb) + 1, 1);
                g_vl(s, xb, y, 23 - y, 1);
                g_line(s, xb - 2, 20, xb, 22, 1), g_line(s, xb + 2, 20, xb, 22, 1);       /* (its head: down into the one shaped) */
                lane++;
            }
    tone_name(t, nm, sizeof nm);
    page_name(s, nm, IN_Y);
    corner(s);
}
static void draw_front(gfx *s)                          /* the sampler's front item: its sample. An audio track's: the sound its chosen clip plays */
{
    const int t = C.trk, audio = P.t[t].type == TY_AUDIO, slot = audio ? c_clip()->au - 1 : P.t[t].type == TY_KIT ? m_cur_slot(&P.t[t]) : 0;
    int i;
    if (slot < 0) {                                     /* a clip that plays nothing yet: a flat line, and the words for it */
        g_hl(s, 2, 25, 124, 1);
        page_name(s, "NO SOUND", IN_Y);
        corner(s);
        return;
    }
    for (i = 0; i < 124; i++) {
        const int h = (int)(d_sample_peak(t, slot, i, 124) * 18);
        g_vl(s, 2 + i, 25 - h, h * 2 + 1, 1);
    }
    page_name(s, d_sample_name(t, slot), IN_Y);
    corner(s);
}

/* Sampling Mode (10): a tape recorder. Its two reels turn while a recording runs. Beside them the track's sixteen
 * clips as the pads lie: one that holds sound is solid, the chosen one has a frame round it, the one being recorded
 * into (or waiting for its bar to be) blinks. A speaker stands at the right while the track hears the input. Under them the level of what would be
 * recorded, and in the name line what it is recorded from, or how far a recording has got */
static void reel(gfx *s, int cx, int cy, int r, float ph)
{
    int i, a;
    for (a = 0; a < 64; a++) {                          /* its rim */
        const float w = (float)a * 6.2831853f / 64.0f;
        g_set(s, cx + (int)lroundf(cosf(w) * (float)r), cy + (int)lroundf(sinf(w) * (float)r), 1);
    }
    for (i = 0; i < 3; i++) {                           /* three spokes, which is what is seen to turn */
        const float w = ph * 6.2831853f + (float)i * 2.0943951f;
        g_line(s, cx, cy, cx + (int)lroundf(cosf(w) * (float)(r - 2)), cy + (int)lroundf(sinf(w) * (float)(r - 2)), 1);
    }
    g_fill(s, cx - 1, cy - 1, 3, 3, 1);
}
/* A kit in Sampling Mode (docs/M0-AUDIT.md 98): a pad pressed is recorded into, so the screen is the recorder, how
 * loud what it would record is, and the name of the pad it goes to. No grid of pads: the pads under the fingers are
 * the grid. A reel is its flange, the tape wound on it, three spokes and a hub; the tape runs from the left reel over
 * two rollers and the heads to the right one, and moves across as the recording runs */
static void tape_reel(gfx *s, int cx, int cy, int pack, float a)
{
    int i, r;
    g_disc(s, cx, cy, pack, 1);
    g_circ(s, cx, cy, 16, 1);
    for (i = 0; i < 3; i++) {
        const float w = a + (float)i * 2.0943951f, c = cosf(w), sn = sinf(w);
        for (r = 5; r <= 15; r++)
            g_set(s, cx + (int)lroundf(c * (float)r), cy + (int)lroundf(sn * (float)r), r > pack);
        if (pack >= 10)
            g_disc(s, cx + (int)lroundf(cosf(w + 1.047f) * 8.0f), cy + (int)lroundf(sinf(w + 1.047f) * 8.0f), 1, 0);
    }
    g_disc(s, cx, cy, 4, 0);
    g_circ(s, cx, cy, 4, 1);
    g_fill(s, cx - 1, cy - 1, 3, 3, 1);
}
static void draw_sampling_kit(gfx *s)
{
    const int t = C.trk, pad = P.t[t].pad_sel & (FD_NPAD - 1);
    const fd_rec *q = rc_get();
    const int on = c_rec_busy() && q->t == t;
    /* a minute is the most a recording holds: the tape is across when it is full, and a third across after ten seconds */
    const float got = on ? sqrtf((float)q->n / (float)(q->cap > 0 ? q->cap : 1)) : 0, a = on ? (float)(C.now % 1500u) / 1500.0f * TAU : 0.3f;
    const int lp = 14 - (int)(got * 8.0f), rp = 6 + (int)(got * 8.0f);
    const float lv = C.rec_src == RS_MIX ? d_meter(FD_NT) : C.rec_src > RS_TRACK ? d_meter(C.rec_src - RS_OF(0)) : rc_in_peak(), v = lv > 1 ? 1 : lv < 0 ? 0 : lv;
    char b[12];
    int i, y;
    tape_reel(s, 20, 19, lp, a), tape_reel(s, 66, 19, rp, a * 1.7f);
    g_line(s, 20 - lp * 6 / 10, 19 + lp * 8 / 10, 28, 41, 1);
    g_line(s, 66 + rp * 6 / 10, 19 + rp * 8 / 10, 58, 41, 1);
    g_hl(s, 30, 42, 27, 1);
    g_circ(s, 30, 40, 2, 1), g_circ(s, 56, 40, 2, 1);
    g_fill(s, 37, 36, 5, 6, 1), g_fill(s, 45, 36, 5, 6, 1);
    for (i = 0; i < 2; i++) {                           /* what would be recorded, as two bars of lamps */
        const int x = 100 + i * 14, h = (int)(sqrtf(v) * 36.0f);
        g_rect(s, x, 3, 10, 40, 1);
        for (y = 0; y < h; y += 3)
            g_fill(s, x + 2, 40 - y - 1, 6, 2, 1);
    }
    snprintf(b, sizeof b, "%.9s", c_pad_name(t, pad));
    if (on) {
        g_disc(s, 8, 54, 6, 1);
        g_text(s, 20, 47, b, 1, 2);
    } else
        g_text(s, 2, 47, b, 1, 2);
}
/* Grab (docs/M0-AUDIT.md 99): how many bars it takes, large, over the eight bars that are kept, the ones it takes filled */
static void draw_grab(gfx *s)
{
    const int bars = 1 << (C.set_grab & 3);
    char b[12];
    int i;
    title_bar(s, "GRAB");
    snprintf(b, sizeof b, "%d BAR%s", bars, bars == 1 ? "" : "S");
    g_textc(s, 64, 14, b, 1, 3);
    for (i = 0; i < 8; i++) {
        const int x = 6 + i * 15;
        if (i >= 8 - bars) g_fill(s, x, 46, 12, 12, 1);
        else g_rect(s, x, 46, 12, 12, 1);
    }
}
/* A scene plays for a station of BAD RECEPTION and is recorded (808): which bar of how many, a box each, the one that plays filling up */
static int draw_rx_scene(gfx *s)
{
    int i, bar, of;
    char b[16];
    if (!c_rx_scene(&bar, &of))
        return 0;
    snprintf(b, sizeof b, "SCENE FOR %d", (C.rx_stn & 7) + 1), title_bar(s, b);
    snprintf(b, sizeof b, "BAR %d/%d", bar, of), g_textc(s, 64, 14, b, 1, 3);
    for (i = 0; i < of; i++) {
        const int x = 64 - of * 15 / 2 + 1 + i * 15, w = i < bar - 1 ? 12 : i > bar - 1 ? 0 : (int)(q_song_tick() % FD_BAR * 12 / FD_BAR);
        g_rect(s, x, 46, 12, 12, 1);
        if (w > 0)
            g_fill(s, x, 46, w, 12, 1);
    }
    return 1;
}
/* The mapping view (docs/M0-AUDIT.md 99): the source on the bar, and under each knob's name how far its value follows
 * it, a bar from the middle to the right or to the left. A value that cannot follow anything is greyed */
/* A track's macros (docs/mockups/move-screen 15), a page as any device's: the track's name in the header, and under each
 * knob its macro's name and a bar for where it stands. One that holds no value is greyed as an idle slot is. A short line
 * over a name: the one turned last, which NAME and a mapping are for */
static void draw_macros_of(gfx *s, int t);
static void draw_macros(gfx *s) { draw_macros_of(s, C.trk); }
static void draw_macros_of(gfx *s, int t)              /* t: a track, or FD_NT + st a strip (248) */
{
    const fd_mm *k = m_mm(&P, t);
    fd_dev d = t < FD_NT ? *c_dev(t) : *sxb_dev(t - FD_NT, SXB_MACS);
    char nm[16];
    int i, np;
    const int pg = t < FD_NT ? c_mac_page(t, &np) : (np = d.npage, C.sxmacpg[t - FD_NT] < np ? C.sxmacpg[t - FD_NT] : 0);
    snprintf(nm, sizeof nm, "%.13s", t < FD_NT ? P.t[t].name : SP_NAME[SP_RA + t - FD_NT]);
    for (i = 0; nm[i]; i++)
        nm[i] = (char)toupper((unsigned char)nm[i]);
    d.npage = np;
    if (nm[0])
        d.name = nm;
    dv_header(s, &d, nm[0] ? "MACROS" : "", pg);
    for (i = 0; i < 8; i++) {
        const int m = pg * 8 + i, cx = (i % 4) * 32, y = 11 + (i / 4) * 27;
        char mb[12], lab[9];
        if (m >= k->nmac)
            break;
        lab_fit(lab, mm_mac_name(k, m, mb));
        g_tiny(s, cx + (32 - g_tinyw(lab, 1)) / 2, y, lab, 1, 1);
        fd_icon(s, PIC_BAR, cx + 4, y + 8, 24, 12, k->mac[m], k->mac[m], 0, t < FD_NT ? t : C.trk);
        if (!c_mac_holds(t, m))
            dv_grey(s, cx + 1, y + 8, 30, 13);
        if (m == C.map_src[ML_MAC] % FD_NMAC)
            g_hl(s, cx + 13, y - 2, 6, 1);
    }
}
static void draw_map(gfx *s)
{
    char t[32];
    int i;
    c_map_title(t, sizeof t);
    title_bar(s, t);
    for (i = 0; i < 8; i++) {
        const int cx = (i % 4) * 32, y = 11 + (i / 4) * 27;
        fd_target g;
        float amt;
        char lab[9];
        if (!c_target(i, &g))
            continue;
        lab_fit(lab, c_par_label(&g));
        g_tiny(s, cx + (32 - g_tinyw(lab, 1)) / 2, y, lab, 1, 1);
        if (!c_map_amount(i, &amt)) {
            dv_grey(s, cx + 1, y, 30, 8);
            continue;
        }
        g_rect(s, cx + 3, y + 9, 27, 9, 1);
        g_vl(s, cx + 16, y + 8, 11, 1);
        if (amt > 0) g_fill(s, cx + 16, y + 11, 1 + (int)(amt * 12.0f + 0.5f), 5, 1);
        else if (amt < 0) g_fill(s, cx + 16 - (int)(-amt * 12.0f + 0.5f), y + 11, 1 + (int)(-amt * 12.0f + 0.5f), 5, 1);
    }
}
static void draw_sampling(gfx *s)
{
    const int t = C.trk, blink = (int)((C.now / 250u) & 1u);
    const fd_rec *q = rc_get();
    const int busy = c_rec_busy(), mine = busy && q->t == t, turning = q->state == RC_ON || q->state == RC_END;
    const float ph = turning ? (float)(C.now % 1500u) / 1500.0f : 0.08f;
    const float lv = C.rec_src == RS_MIX ? d_meter(FD_NT) : C.rec_src > RS_TRACK ? d_meter(C.rec_src - RS_OF(0)) : rc_in_peak();
    char b[16];
    int i;
    if (P.t[t].type == TY_KIT) {
        draw_sampling_kit(s);
        return;
    }
    reel(s, 14, 16, 12, ph), reel(s, 44, 16, 12, ph + 0.17f);
    g_hl(s, 14, 3, 31, 1);                              /* the tape between them */
    for (i = 0; i < FD_NC; i++) {
        const int x = 64 + (i % 4) * 9, y = 2 + (i / 4) * 7, has = P.t[t].clip[i].au != 0;
        if (mine && q->c == i) {
            if (blink) g_fill(s, x, y, 7, 5, 1);
            else g_rect(s, x, y, 7, 5, 1);
        } else if (has) g_fill(s, x, y, 7, 5, 1);
        else g_rect(s, x, y, 7, 5, 1);
        if (i == P.t[t].clip_sel && !(mine && q->c == i))
            g_rect(s, x - 1, y - 1, 9, 7, 1);
    }
    if (P.t[t].ain) {                                   /* the track hears the input: a speaker, sounding */
        g_fill(s, 106, 11, 4, 8, 1);
        g_line(s, 110, 11, 115, 6, 1), g_line(s, 110, 18, 115, 23, 1), g_vl(s, 115, 6, 18, 1);
        g_vl(s, 119, 10, 10, 1), g_vl(s, 123, 7, 16, 1);
    }
    g_rect(s, 1, 34, 126, 8, 1);                        /* the level of what would be recorded */
    g_fill(s, 3, 36, (int)((lv > 1 ? 1 : lv < 0 ? 0 : lv) * 122), 4, 1);
    if (!busy)
        snprintf(b, sizeof b, "%s", c_rec_name(C.rec_src));
    else if (q->state == RC_WAIT)
        snprintf(b, sizeof b, "WAIT");
    else
        snprintf(b, sizeof b, "REC %d.%d", q->n / FD_SR, (q->n * 10 / FD_SR) % 10);
    page_name(s, b, IN_Y);
}

/* TUMBLE (7.6): the polygon as it turns, and the notes in it. One that has just struck a wall is drawn larger. With
 * the clock stopped the polygon stands still and its notes lie in rows, so that how many there are can be counted */
static void draw_tumbler(gfx *s, int cx, int cy, int r)
{
    const int t = C.trk, raw = (int)lroundf(P.t[t].seqp[TB_SIDES]), sides = raw < 3 ? 3 : raw > 8 ? 8 : raw;
    const fd_clip *c = c_clip();
    const float *v = q_tumble(t);
    const int live = v[1] > 0;
    const float a0 = live ? v[0] : -1.5708f;
    int i;
    for (i = 0; i < sides; i++) {
        const float a = a0 + (float)i * 6.2832f / (float)sides, b = a0 + (float)(i + 1) * 6.2832f / (float)sides;
        g_line(s, cx + (int)lroundf((float)r * cosf(a)), cy + (int)lroundf((float)r * sinf(a)), cx + (int)lroundf((float)r * cosf(b)), cy + (int)lroundf((float)r * sinf(b)), 1);
    }
    for (i = 0; i < c->tn && i < FD_NBALL; i++) {
        const float bx = live ? v[2 + i * 4] : ((float)(i % 4) - 1.5f) * 0.26f, by = live ? v[3 + i * 4] : -0.26f + (float)(i / 4) * 0.26f;
        const int d = live && v[5 + i * 4] > 0 ? 2 : 1;
        g_fill(s, cx + (int)lroundf(bx * (float)r) - d, cy + (int)lroundf(by * (float)r) - d, 2 * d + 1, 2 * d + 1, 1);
    }
}

static const char *layout_name(int t)              /* what the pads are laid out as, in a word */
{
    return P.t[t].type == TY_KIT ? (m_kit_both(&P.t[t]) ? "32 PADS" : m_kit_lays(&P.t[t]) ? "LAYERS" : m_kit_pitch(&P.t[t]) ? "PITCHES" : "VELOCITY") : FD_LAYOUT_NAME[m_layout(&P.t[t]) % LY_N];
}

/* The chosen kit pad's layers, for a moment after a press among them (docs/M0-AUDIT.md 82): the pad and its mode along
 * the top, the chosen layer's name large, which of how many it is, and the pad's eight places: one that holds a layer
 * is a box, the chosen one is filled, a muted one has a bar through it, and one that has just sounded has a dot.
 * Every text has a slot of its own and is cut to it. 0: there is no kit to show */
static int draw_layers(gfx *s)
{
    const int t = C.trk;
    const fd_track *k = &P.t[t];
    const int p = k->pad_sel & (FD_NPAD - 1), n = m_lay_n(k, p), cur = k->lay_sel < n ? k->lay_sel : 0, mode = (int)(k->slot[p].strip[PS_MODE] + 0.5f) % PM_N;
    static uint8_t seen[FD_NLAY];
    static uint32_t at[FD_NLAY];
    static int of = -1;
    char a[12], b[12], c[20];
    int i;
    if (k->type != TY_KIT)
        return 0;
    snprintf(a, sizeof a, "%.10s", c_pad_name(t, p));
    snprintf(b, sizeof b, "%.10s", c_slot_name(t, m_lay_slot(k, p, cur)));
    snprintf(c, sizeof c, "LAYER %d OF %d", cur + 1, n);
    SM(s, 3, 3, a);
    SM(s, GW - 3 - g_textw(FD_PM_NAME[mode], 1), 3, FD_PM_NAME[mode]);
    g_textc(s, GW / 2, 16, b, 1, 2);
    g_textc(s, GW / 2, 35, c, 1, 1);
    for (i = 0; i < FD_NLAY; i++) {
        const int x = 5 + i * 15, y = 49, sl = i < n ? m_lay_slot(k, p, i) : -1;
        if (sl < 0) {
            g_fill(s, x + 5, y + 4, 2, 2, 1);
            continue;
        }
        {
            const uint8_t hn = (uint8_t)d_lay_hits(t, sl);
            if (of == t * FD_NPAD + p && hn != seen[i])
                at[i] = C.now ? C.now : 1;
            seen[i] = hn;
        }
        if (i == cur) g_fill(s, x, y, 12, 10, 1);
        else g_rect(s, x, y, 12, 10, 1);
        if (k->slot[sl].lay[LA_MUTE] > 0.5f)
            g_hl(s, x + 2, y + 5, 8, i != cur);
        else if (at[i] && C.now - at[i] < 300u)
            g_fill(s, x + 4, y + 3, 4, 4, i != cur);
    }
    of = t * FD_NPAD + p;
    return 1;
}

/* The track's clips, for a moment after one is chosen in Note Mode (docs/M0-AUDIT.md 98): the chosen clip's number
 * large, and the track's sixteen places as boxes, four by four: one that holds something has a play mark, the chosen
 * one is lit, an empty place is a dot. Boxes with play marks, so that they are not taken for steps */
static void draw_clip_pop(gfx *s)
{
    const int t = C.trk, sel = P.t[t].clip_sel;
    char b[4];
    int i, k;
    g_text(s, 4, 6, "CLIP", 1, 2);
    snprintf(b, sizeof b, "%d", sel + 1);
    g_text(s, 4, 26, b, 1, 4);
    for (i = 0; i < FD_NC && i < 16; i++) {
        const int x = 62 + (i % 4) * 16, y = 2 + (i / 4) * 15;
        if (!c_clip_has(t, i) && i != sel) {
            g_fill(s, x + 6, y + 5, 2, 2, 1);
            continue;
        }
        if (i == sel) g_fill(s, x, y, 14, 13, 1);
        else g_rect(s, x, y, 14, 13, 1);
        if (c_clip_has(t, i))
            for (k = 0; k < 4; k++)
                g_vl(s, x + 5 + k, y + 3 + k, 7 - 2 * k, i != sel);
    }
}

/* MONITOR's picture: the notes sounding, large, each with its velocity as a bar under it; up to four side by side.
 * Nothing sounding: the last note, greyed; none yet: its box, large */
/* A modulator at the chain: its shape across the screen and a dot where it is now, its name under it. LFO: one cycle
 * as SHAPE, BEND and PHASE make it. RANDOM: what it made, the last three seconds, scrolling. ENVELOPE: its corners. */
static float lfo_at(int shape, float bend, float p)
{
    static const float SH[8] = { 0.7f, -0.4f, 0.2f, -0.9f, 0.5f, -0.1f, 0.85f, -0.6f };
    int k;
    if (shape != 4 && bend != 0)
        p = powf(p, powf(4.0f, -bend));
    switch (shape) {
    case 1: return p < 0.5f ? 4 * p - 1 : 3 - 4 * p;
    case 2: return 1 - 2 * p;
    case 3: return 2 * p - 1;
    case 4: return p < 0.5f + 0.45f * bend ? 1.0f : -1.0f;
    case 5: return SH[(int)(p * 4) & 7];
    case 6: k = (int)(p * 4) > 3 ? 3 : (int)(p * 4); return SH[k] + (SH[k + 1] - SH[k]) * (1 - cosf(3.14159265f * (p * 4 - (float)k))) / 2;
    default: return sinf(6.2831853f * p);
    }
}
static void draw_modz(gfx *s, int t, int slot)
{
    enum { X0 = 2, Y0 = 10, W = 124, H = 34 };
    static uint8_t hist[FD_NT + 3][FD_NMOD][W];        /* (a track's, or a strip's at FD_NT + st: 248) */
    static uint32_t hat[FD_NT + 3][FD_NMOD];
    const fd_mm *k = m_mm(&P, t);
    const float *v = k->modp[slot];
    const int kind = k->mod[slot], off = (k->modoff >> slot & 1) != 0;
    uint8_t o[FD_MOVIEW];
    char nm[16];
    int i, px = -1, py = -1, live;
    const int up = (int)lroundf(v[kind == MO_LFO ? 9 : kind == MO_RANDOM ? 8 : 10]) == 1;
    live = mods_view(t, slot, o) && !off;
#define YOF(u) (Y0 + H - 1 - (int)lroundf(((u) + 1) / 2 * (H - 1)))
    dv_header(s, t < FD_NT ? dev_of(t, DV_MOD1 + slot) : dev_mod(kind), 0, 0);
    if (kind == MO_LFO) {
        const int shape = (int)lroundf(v[0]);
        const float bend = v[6] * 2 - 1, ph = v[4], dep = v[5];
        for (i = 0; i < W; i++) {
            const float y0 = lfo_at(shape, bend, fmodf((float)i / (float)(W - 1) + ph, 1.0f)), u = up ? (y0 + 1) * dep - 1 : y0 * dep;
            const int yy = YOF(u);
            if (px >= 0) g_line(s, px, py, X0 + i, yy, 1);
            px = X0 + i, py = yy;
        }
        if (live) {
            const float u = up ? ((float)o[0] / 127.5f - 1) * 2 - 1 : (float)o[0] / 127.5f - 1;
            g_disc(s, X0 + o[2] * (W - 1) / 255, YOF(u), 2, 1);
        }
    } else if (kind == MO_RANDOM) {                     /* a point each 25 ms, however often the screen is drawn */
        int n = (int)((C.now - hat[t][slot]) / 25u);
        if (n > W || hat[t][slot] == 0) n = W, hat[t][slot] = C.now;
        if (n > 0) {
            memmove(hist[t][slot], hist[t][slot] + n, (size_t)(W - n));
            memset(hist[t][slot] + W - n, live ? o[0] : 128, (size_t)n);
            hat[t][slot] += (uint32_t)n * 25u;
        }
        for (i = 0; i < W; i++) {
            const float u0 = (float)hist[t][slot][i] / 127.5f - 1, u = up ? u0 * 2 - 1 : u0;
            const int yy = YOF(u);
            if (px >= 0) { g_vl(s, X0 + i, yy < py ? yy : py, abs(yy - py) + 1, 1); }
            px = X0 + i, py = yy;
        }
        if (live) g_disc(s, X0 + W - 2, py, 2, 1);
    } else {                                            /* ENVELOPE: its corners; HOLD at its top holds while a key is down */
        const int type = (int)lroundf(v[0]), held = v[3] >= 0.999f;
        float xs[7], ys[7], tot = 0, sp[6];
        int ids[6], n = 0, j;
        const float su = v[4];
        ids[n++] = 1;
        if (type != 1) ids[n++] = 2;
        if (type != 0 && !(type == 2 && held)) ids[n++] = 3;
        if (type != 1 && (type == 0 || held)) ids[n++] = -1;
        ids[n++] = 5;
        for (j = 0; j < n; j++)
            sp[j] = ids[j] < 0 ? 0.6f : 0.12f + 0.88f * v[ids[j]], tot += sp[j];
        xs[0] = 0, ys[0] = 0;
        for (j = 0; j < n; j++) {
            xs[j + 1] = xs[j] + sp[j] / tot;
            ys[j + 1] = ids[j] == 1 ? 1 : ids[j] == 2 ? su : ids[j] == 3 ? (type == 1 ? 1 : su) : ids[j] < 0 ? su : 0;
        }
        for (j = 0; j < n; j++)
            g_line(s, X0 + (int)lroundf(xs[j] * (W - 1)), Y0 + H - 1 - (int)lroundf(ys[j] * (H - 1)),
                   X0 + (int)lroundf(xs[j + 1] * (W - 1)), Y0 + H - 1 - (int)lroundf(ys[j + 1] * (H - 1)), 1);
        if (live && o[1]) {                             /* the dot: along its stage, at its level */
            const int st = o[1], want = st == 1 ? 1 : st == 2 ? 2 : st == 3 ? 3 : st == 4 ? -1 : 5;
            const float lvl = (float)o[3] / 255.0f;
            for (j = 0; j < n && ids[j] != want; j++)
                ;
            if (j < n) {
                const float y0 = ys[j], y1 = ys[j + 1], f = st == 3 || st == 4 || fabsf(y1 - y0) < 1e-4f ? 0.5f : fminf(1, fmaxf(0, (lvl - y0) / (y1 - y0)));
                g_disc(s, X0 + (int)lroundf((xs[j] + (xs[j + 1] - xs[j]) * f) * (W - 1)), Y0 + H - 1 - (int)lroundf(lvl * (H - 1)), 2, 1);
            }
        }
    }
#undef YOF
    if (off)
        g_dith(s, X0, Y0, W, H);
    snprintf(nm, sizeof nm, "%s %d", FD_MOD_NAME[kind % MO_N], slot + 1);
    page_name(s, nm, IN_Y);
}
static void draw_monitor(gfx *s, int t, int slot)
{
    uint8_t m[FD_ZMON];
    int pit[4], vel[4], n = 0, i, j, ghost = 0;
    if (!z_monitor(t, slot, m))
        return;
    for (i = 0; i < m[4] && n < 4; i++) {               /* newest first: a sounding pitch's velocity is its newest start */
        const uint8_t *r = m + 32 + 12 * i;
        if (r[9] && (m[16 + r[8] / 8] >> (r[8] & 7) & 1)) {
            for (j = 0; j < n && pit[j] != r[8]; j++)
                ;
            if (j == n)
                pit[n] = r[8], vel[n] = r[9], n++;
        }
    }
    if (!n)
        for (i = 0; i < m[4]; i++)
            if (m[32 + 12 * i + 9]) {
                pit[0] = m[32 + 12 * i + 8], vel[0] = m[32 + 12 * i + 9], n = 1, ghost = 1;
                break;
            }
    if (!n) {
        big(s, ic_monitor, 46, 8);
        return;
    }
    for (i = 0; i < n - 1; i++)                         /* low to high, as on the keys */
        for (j = i + 1; j < n; j++)
            if (pit[j] < pit[i]) {
                int a = pit[i], b = vel[i];
                pit[i] = pit[j], vel[i] = vel[j], pit[j] = a, vel[j] = b;
            }
    for (i = 0; i < n; i++) {
        const int w = GW / n, x0 = i * w;
        char nm[8];
        int k = 4;
        c_note_name(t, pit[i], 0, nm, sizeof nm);
        while (k > 1 && g_textw(nm, k) > w - 4)
            k--;
        if (g_textw(nm, k) > w - 2) g_tiny(s, x0 + (w - g_tinyw(nm, 1)) / 2, 20, nm, 1, 1);     /* (four of BRACKISH's) */
        else g_textc(s, x0 + w / 2, 22 - 4 * k, nm, 1, k);
        g_rect(s, x0 + 3, 44, w - 6, 6, 1);
        g_fill(s, x0 + 3, 44, vel[i] * (w - 6) / 127, 6, 1);
    }
    if (ghost)
        for (j = 0; j < 52; j++)
            for (i = 0; i < GW; i++)
                if ((i + j) & 1)
                    g_set(s, i, j, 0);
}

/* an ARP's front (docs/DEVICES-PLAN.md 2.1). A step held: its kind and its semitones, large. Else the notes it is
 * walking as a path, low to high, the one just played filled; nothing held, its pattern's name; along the bottom its
 * sixteen steps, the one playing lit */
static void draw_arp(gfx *s, int t, int sl)
{
    uint8_t v[FD_ZVIEW];
    const int hs = c_arp_held(), ml = (int)lroundf(P.t[t].mfxp[sl][11]);
    const fd_param *pp = &c_dev(t)->par[1];
    int i, n;
    z_view(t, sl, v);
    if (hs >= 0) {
        const int k = P.t[t].mblob[sl][hs], tr = P.t[t].mblob[sl][16 + hs];
        char b[16];
        snprintf(b, sizeof b, "STEP %d", hs + 1);
        title_bar(s, b);
        steps_sign(s, 2 + g_tinyw(b, 1) + 3, 0);        /* (as far from the title as in a device's header) */
        g_textc(s, 64, 16, k >= 0 && k < 14 ? C_ARP_KIND[k] : "?", 1, g_textw(C_ARP_KIND[k >= 0 && k < 14 ? k : 0], 3) <= 126 ? 3 : 2);
        snprintf(b, sizeof b, "%+d", tr);
        g_textc(s, 64, 42, tr ? b : "0", 1, 2);
        return;
    }
    n = v[2] > 16 ? 16 : v[2];
    if (n) {
        int px = -1, py = -1, last = 0;
        for (i = 0; i < 16 && v[16 + i]; i++)
            last = i;
        for (i = 0; i < 16 && v[16 + i]; i++) {
            const int r = v[16 + i] - 1, x = 4 + i * 120 / (last ? last + 1 : 1) + 2, y = 44 - (n > 1 ? r * 38 / (n - 1) : 19);
            if (px >= 0)
                g_line(s, px, py, x, y, 1);
            g_rect(s, x - 2, y - 2, 5, 5, 1);
            px = x, py = y;
        }
    } else {
        const int pat = (int)lroundf(P.t[t].mfxp[sl][1]);
        big(s, ic_arp, 46, 0);
        if (pp->choices && pat >= 0 && pat <= (int)pp->max)
            g_textc(s, 64, 38, pp->choices[pat], 1, 2);
    }
    for (i = 0; i < 16; i++) {
        const int x = 2 + i * 8, k = P.t[t].mblob[sl][i];
        if (i >= ml) g_hl(s, x + 1, 62, 4, 1);
        else if (v[0] == i + 1) g_fill(s, x, 56, 6, 7, 1);
        else if (k == 1) g_dots(s, x, 59, 6, 2);
        else g_rect(s, x, 56, 6, 7, 1);
    }
}

/* devices group 5 at their fronts (docs/DEVICES-PLAN.md 2.4, 2.7, 2.8). CHORALROOT: the chord's name large, its eight keys under it */
static void draw_croot(gfx *s, int t, int sl)
{
    uint8_t v[FD_ZVIEW];
    const int keys = P.t[t].mblob[sl][0] & 255;
    char nm[24];
    int i, k = 4;
    z_view(t, sl, v);
    if (v[0]) {
        z_chord_name(keys, v[11], v[12] - 1, nm, sizeof nm);
        while (k > 1 && g_textw(nm, k) > 124)
            k--;
        g_textc(s, 64, 24 - 4 * k, nm, 1, k);
    } else
        big(s, ic_croot, 46, 4);
    for (i = 0; i < 8; i++) {                           /* the keys: types on the left, extensions on the right, filled when down */
        const int x = 2 + i * 16, y = 46;
        if (keys >> i & 1) g_fill(s, x, y, 13, 9, 1);
        else g_rect(s, x, y, 13, 9, 1);
    }
}
/* HARMONOSCOPE's front (docs/HARMONOSCOPE.md): its header lit with the format at the right; the chord three times the
 * face's size, running along and back when too long (never smaller); two octaves of keys, a lit white key filled, a lit
 * black one hollow. Each chord that settles is said */
static void hs_line(const hs_chord *c, int f, char *o, int cap)
{
    int i, at = 0;
    o[0] = 0;
    if (f == 0 || f == 3) {
        snprintf(o, (size_t)cap, "%s", f == 0 ? c->name : c->roman);
        return;
    }
    for (i = 0; i < c->n && at < cap - 8; i++)
        at += snprintf(o + at, (size_t)(cap - at), "%s%s", i ? " " : "", f == 1 ? c->note[i] : f == 2 ? c->deg[i] : c->solf[i]);
}
static uint8_t g_hs_said[FD_NT][FD_NMFX];
static void draw_hscope(gfx *s, int t, int sl)
{
    static const char *const FMT[5] = { "NAME", "NOTES", "DEGREES", "ROMAN", "SOLFEGE" };
    const int f = (int)lroundf(P.t[t].mfxp[sl][0]) % 5;
    hs_chord c;
    uint8_t p[8], v[FD_ZVIEW], on[128];
    int np = 0, i, n = 0, x;
    char line[96];
    g_fill(s, 0, 0, 128, 9, 1);
    g_text(s, 2, 1, "HARMONOSCOPE", 0, 1);
    g_text(s, 126 - g_textw(FMT[f], 1), 1, FMT[f], 0, 1);
    z_view(t, sl, v);
    if (v[0] == 'H' && v[44] != g_hs_said[t][sl]) {   /* a chord has stood a moment: said in words */
        hs_chord sc;
        int key = 0;
        g_hs_said[t][sl] = v[44];
        for (i = 0; i < v[2]; i++)
            key |= 1 << (v[3 + i] % 12);
        if (v[2]) {
            hs_name(key, v[3] % 12, P.root, P.scale, P.t[t].mfxp[sl][2] >= 0.5f, &sc);
            if (sc.tmpl >= 0)                           /* (a chord with a name: two notes that make none are not said) */
                say("%s", f == 3 ? sc.rwords : sc.words);
        }
    }
    memset(on, 0, sizeof on);
    if (c_hs_chord(t, sl, &c, p, &np)) {
        int w;
        hs_line(&c, f, line, sizeof line);
        w = (int)strlen(line) * 18 - 3;
        if (w <= 124)
            g_texta(s, 64 - w / 2, 12, line, 1, 3);
        else {                                          /* too long: it runs along and back, resting at each end */
            const int span = w - 124, per = span * 30 + 1200, u = (int)(q_ms() % (uint32_t)(2 * per + 1600));
            const int off = u < 800 ? 0 : u < 800 + per ? (u - 800) * span / per : u < 1600 + per ? span : span - (u - 1600 - per) * span / per;
            g_texta(s, 2 - off, 12, line, 1, 3);
            g_fill(s, 0, 10, 2, 26, 0), g_fill(s, 126, 10, 2, 26, 0);
        }
        for (i = 0; i < np; i++) {
            int q = p[i];
            while (q < 48) q += 12;
            while (q > 71) q -= 12;
            on[q] = 1;
        }
    } else
        g_textc(s, 64, 18, "PLAY A CHORD", 1, 1);
    for (i = 48, n = 0; i <= 71; i++)                   /* the white keys, then the black ones over them */
        if (!((0x54a >> (i % 12)) & 1)) {
            x = 1 + n * 9, n++;
            if (on[i]) g_fill(s, x, 39, 8, 24, 1); else g_rect(s, x, 39, 8, 24, 1);
        }
    for (i = 48, n = 0; i <= 71; i++) {
        if (!((0x54a >> (i % 12)) & 1)) { n++; continue; }
        x = 1 + n * 9 - 3;
        g_fill(s, x - 1, 39, 7, 15, 0);
        if (on[i]) g_rect(s, x, 39, 5, 14, 1); else g_fill(s, x, 39, 5, 14, 1);
    }
}
/* RAKE: the ring of the chord's notes, the pick going round it */
static void draw_rake(gfx *s, int t, int sl)
{
    uint8_t v[FD_ZVIEW];
    int i;
    z_view(t, sl, v);
    if (!v[0]) {                                        /* no chord on the ring yet */
        big(s, ic_rake, 46, 8);
        return;
    }
    for (i = 0; i < 48; i++)
        g_fill(s, 64 + (int)lroundf(26.0f * sinf((float)i * 0.1309f)), 32 - (int)lroundf(26.0f * cosf((float)i * 0.1309f)), 1, 1, 1);
    for (i = 0; i < v[0]; i++) {
        const float a = 6.2831853f * (float)i / (float)v[0];
        g_fill(s, 63 + (int)lroundf(22.0f * sinf(a)), 31 - (int)lroundf(22.0f * cosf(a)), 3, 3, 1);
    }
    {
        const float a = 6.2831853f * (float)v[1] / 256.0f;
        g_line(s, 64, 32, 64 + (int)lroundf(30.0f * sinf(a)), 32 - (int)lroundf(30.0f * cosf(a)), 1);
    }
}
/* GRIII: the chosen voice's ring large, its name in the middle */
static void draw_griii(gfx *s, int t, int sl)
{
    static const char *const VN[4] = { "KICK", "SNARE", "HAT", "PERC" };
    uint8_t v[FD_ZVIEW];
    const int vc = C.gr_voice & 3;
    uint32_t bits;
    int i, len;
    z_view(t, sl, v);
    memcpy(&bits, v + 4 * vc, 4);
    len = v[20 + vc] ? v[20 + vc] : 16;
    for (i = 0; i < len; i++) {
        const float a = 6.2831853f * (float)i / (float)len;
        const int x = 63 + (int)lroundf(27.0f * sinf(a)), y = 31 - (int)lroundf(27.0f * cosf(a)), now = Q.playing && v[16 + vc] == i;
        if (now) g_fill(s, x - 1, y - 1, 5, 5, 1);
        else if (bits >> i & 1) g_fill(s, x, y, 3, 3, 1);
        else g_fill(s, x + 1, y + 1, 1, 1, 1);
    }
    g_textc(s, 64, P.t[t].mblob[sl][8 * vc + 7] ? 16 : 24, VN[vc], 1, 2);
    if (P.t[t].mblob[sl][8 * vc + 7])
        g_textc(s, 64, 42, "MUTED", 1, 2);
}

/* The page list on a held Capture (docs/mockups/move-screen 25): the marked device's name; its eight places as a chain, the
 * marked one filled; the marked page's name, large; and three rows of eight pages, numbered: the thirty-two pads */
const char *c_pl_name(int t, int dv, int pg)
{
    static char b[12];
    const fd_dev *d;
    if (pg < 0)
        return "FRONT";
    if (dv == DV_MACS) {                                /* (the macros' pages have no names: which of them it holds) */
        snprintf(b, sizeof b, "%d-%d", pg * 8 + 1, P.t[t].nmac < pg * 8 + 8 ? P.t[t].nmac : pg * 8 + 8);
        return b;
    }
    d = c_dev_at(t, dv);
    return sc_kind_at(t, dv, pg) ? sc_kind_at(t, dv, pg) : pg < d->npage ? d->page[pg].name : "";
}
/* each kind of effect's sign in the page list's chain, 9 by 7, the leftmost dot the highest bit, by FD_INSERT_NAME's order;
 * NONE is the plug of one made outside the engine (docs/mockups/move-screen 28, 45-effect-icons.txt) */
static const uint16_t PL_FX[IN_N][7] = {
        { 0x044, 0x044, 0x0FE, 0x0FE, 0x07C, 0x010, 0x010 }   /* NONE: the plug */,
        { 0x0E0, 0x110, 0x110, 0x011, 0x011, 0x011, 0x00E }   /* DRIVE */,
        { 0x007, 0x004, 0x004, 0x03C, 0x020, 0x020, 0x1E0 }   /* CRUSH */,
        { 0x008, 0x014, 0x1E4, 0x004, 0x002, 0x002, 0x001 }   /* FILTER */,
        { 0x000, 0x00F, 0x010, 0x020, 0x040, 0x080, 0x100 }   /* COMP */,
        { 0x010, 0x010, 0x090, 0x1FF, 0x002, 0x002, 0x000 }   /* EQ */,
        { 0x010, 0x010, 0x054, 0x054, 0x054, 0x155, 0x155 }   /* TREMOLO */,
        { 0x0C0, 0x121, 0x012, 0x0CC, 0x121, 0x012, 0x00C }   /* CHORUS */,
        { 0x1C7, 0x145, 0x145, 0x145, 0x145, 0x145, 0x17D }   /* PULSE GATE */,
        { 0x100, 0x100, 0x120, 0x120, 0x124, 0x124, 0x125 }   /* DELAY */,
        { 0x100, 0x140, 0x160, 0x170, 0x178, 0x17C, 0x17E }   /* REVERB */,
        { 0x007, 0x004, 0x000, 0x038, 0x020, 0x020, 0x1E0 }   /* LOFI */,
        { 0x100, 0x100, 0x120, 0x120, 0x124, 0x124, 0x125 }   /* CAT DELAY */,
        { 0x100, 0x140, 0x160, 0x170, 0x178, 0x17C, 0x17E }   /* CAT VERB */,
        { 0x007, 0x004, 0x000, 0x038, 0x020, 0x020, 0x1E0 }   /* CAT LOFI */,
        { 0x000, 0x00F, 0x010, 0x020, 0x040, 0x080, 0x100 }   /* CAT COMP */,
        { 0x000, 0x111, 0x199, 0x155, 0x133, 0x111, 0x000 }   /* DESTROY */,
        { 0x180, 0x180, 0x003, 0x003, 0x080, 0x000, 0x002 }   /* ECHO */,
        { 0x071, 0x08A, 0x104, 0x104, 0x104, 0x088, 0x070 }   /* BLACKHOLE */,
        { 0x0C0, 0x121, 0x012, 0x0CC, 0x121, 0x012, 0x00C }   /* CAT CHOR */,
        { 0x155, 0x155, 0x155, 0x155, 0x155, 0x1FF, 0x000 }   /* FLANGER */,
        { 0x139, 0x129, 0x0AA, 0x0AA, 0x0AA, 0x044, 0x044 }   /* PHASER */,
        { 0x180, 0x180, 0x180, 0x1AB, 0x003, 0x003, 0x000 }   /* DJ EQ */,
        { 0x183, 0x044, 0x044, 0x028, 0x028, 0x010, 0x000 }   /* DUCK */,
        { 0x0C6, 0x129, 0x129, 0x0C6, 0x101, 0x082, 0x07C }   /* TAPE ECHO */,
        { 0x1FF, 0x101, 0x16D, 0x16D, 0x101, 0x17D, 0x1FF }   /* CASSETTE */,
        { 0x000, 0x044, 0x082, 0x1D7, 0x082, 0x044, 0x000 }   /* MOTION */,
        { 0x07C, 0x0C6, 0x129, 0x111, 0x129, 0x0C6, 0x07C }   /* RINGS */,
        { 0x1FF, 0x0E0, 0x110, 0x111, 0x011, 0x011, 0x00E }   /* LIMIT */,
        { 0x010, 0x010, 0x07C, 0x010, 0x010, 0x000, 0x07C }   /* UTILITY */,
        { 0x010, 0x054, 0x092, 0x1D7, 0x092, 0x054, 0x010 }   /* WIDTH */,
        { 0x1FF, 0x101, 0x161, 0x111, 0x10D, 0x101, 0x1FF }   /* SCOPE */,
        { 0x100, 0x140, 0x150, 0x150, 0x154, 0x154, 0x155 }   /* SPECTRUM */,
        { 0x000, 0x060, 0x091, 0x10A, 0x004, 0x000, 0x155 }   /* EQ 8 */,
        { 0x180, 0x18C, 0x1FF, 0x18C, 0x1AD, 0x1AD, 0x1AD }   /* GATE */,
        { 0x1E0, 0x120, 0x12C, 0x12C, 0x12D, 0x12D, 0x1ED }   /* STUTTER */,
        { 0x100, 0x140, 0x150, 0x155, 0x150, 0x140, 0x100 }   /* RESONATOR */,
        { 0x010, 0x038, 0x054, 0x010, 0x000, 0x133, 0x0CC }   /* PITCH */
};
/* the mixer's pages in the page list (docs/mockups/move-screen 29, 49-mixer-icons.txt): TRACK, LEVEL, PAN, SEND A, SEND B,
 * MASTER, 9 by 7 as PL_FX; and CLIP's pad, 7 by 5 */
static const uint16_t PL_MIX[6][7] = { { 0x046, 0x049, 0x0E9, 0x046, 0x040, 0x040, 0x040 }, { 0x006, 0x006, 0x036, 0x036, 0x1B6, 0x1B6, 0x1B6 }, { 0x07C, 0x082, 0x105, 0x109, 0x111, 0x082, 0x07C }, { 0x010, 0x008, 0x1F8, 0x008, 0x010, 0x000, 0x100 }, { 0x010, 0x008, 0x1F8, 0x008, 0x010, 0x000, 0x140 }, { 0x1FF, 0x000, 0x044, 0x145, 0x155, 0x155, 0x155 } };
static const uint8_t PL_CLIP[5] __attribute__((unused)) = { 0x77, 0x77, 0x00, 0x77, 0x77 };
static void pl_dotted(gfx *s, int x, int y, int h)
{
    int i;
    for (i = 0; i < 13; i += 2)
        g_set(s, x + i, y, 1), g_set(s, x + i, y + h - 1, 1);
    for (i = 0; i < h; i += 2)
        g_set(s, x, y + i, 1), g_set(s, x + 12, y + i, 1);
}
static void pl_box9(gfx *s, int x, const uint16_t *ic, int on)   /* a box of the chain, and its sign */
{
    int j, q;
    if (on) g_fill(s, x, 7, 13, 11, 1);
    else g_rect(s, x, 7, 13, 11, 1);
    for (j = 0; j < 7; j++)
        for (q = 0; q < 9; q++)
            if (ic[j] >> (8 - q) & 1)
                g_set(s, x + 2 + q, 9 + j, !on);
}
static void pl_page(gfx *s, int x, int y, int num, int on)          /* a page, its upper right corner folded, its number in it */
{
    char b[4];
    g_rect(s, x, y, 13, 9, 1);
    if (on) g_fill(s, x, y, 13, 9, 1);
    g_hl(s, x + (on ? 10 : 11), y, on ? 3 : 2, 0), g_set(s, x + 12, y + 1, 0);
    if (on) g_hl(s, x + 11, y + 1, 2, 0), g_set(s, x + 12, y + 2, 0);
    else g_set(s, x + 10, y + 1, 1), g_hl(s, x + 10, y + 2, 3, 1);
    snprintf(b, sizeof b, "%d", num);
    g_tiny(s, x + (12 - g_tinyw(b, 1)) / 2, y + 2, b, !on, 1);
}
static void pl_name(gfx *s, const char *p)                         /* the page's name, large; too long, cut and run along */
{
    const int w = g_textw(p, 2);
    if (w > 126) {
        const int over = w - 126;
        const uint32_t run = (uint32_t)over * 40u, u = (C.now - C.pl_at) % (2000u + run);
        g_text(s, 1 - (u < 1000u ? 0 : u < 1000u + run ? (int)((u - 1000u) / 40u) : over), 21, p, 1, 2);
    } else
        g_textc(s, 64, 21, p, 1, 2);
}
static void draw_mix_pages(gfx *s)                                 /* the mixer's nine pages (docs/mockups/move-screen 29) */
{
    static const int CLASSIC[3] = { IN_DELAY, IN_REVERB, IN_CHORUS };     /* (a return's own delay, reverb or chorus) */
    const int sp = C.pl_dv, st = c_mx_strip();
    int i, j, q;
    (void)CLASSIC;
    {                                                   /* MIXER; with a strip marked, its marked box's name: MIX or the effect (220, 227) */
        const char *top = st < 0 ? "MIXER" : sxb_ok(st, C.pl_sx) ? sxb_dev(st, C.pl_sx)->name : "MIX";
        g_tiny(s, (129 - g_tinyw(top, 1)) / 2, 0, top, 1, 1);
    }
    for (i = 0; i < 8; i++) {
        const int x = 1 + 16 * i, pg = i + 1;
        const uint16_t *ic = (pg == SP_RA || pg == SP_RB) && m_sx_n(&P, pg - SP_RA) ? PL_FX[m_sx_kind(&P, pg - SP_RA, 0) % IN_N] : PL_MIX[pg < SP_RA ? pg - 1 : pg < SP_MASTER ? 1 : 5];
        if (i)
            g_hl(s, x - 3, 12, 3, 1);
        pl_box9(s, x, ic, sp == pg);
    }
    pl_name(s, SP_NAME[sp % SP_N]);
    for (i = 0; i < 24; i++) {                          /* a strip: its chain on the first row, MIX and its effects; the marked effect's pages on the second (227) */
        const int x = 1 + 16 * (i % 8), y = 37 + 9 * (i / 8);
        if (st >= 0 && i < 8 && i < c_sx_pl_n(st)) {
            const int box = c_sx_pl_box(st, i);         /* (SEQ, its effects, then MIX: 241, 243) */
            const uint16_t *ic = box == 0 ? PL_MIX[1] : box == SXB_SEQ ? PL_SEQ9 : box == SXB_MACS ? PL_MAC9 : sxb_mod(st, box) >= 0 ? PL_MOD9 : PL_FX[m_sx_kind(&P, st, box - 1) % IN_N];
            const int on = box == C.pl_sx;
            if (on) g_fill(s, x, y, 13, 9, 1);
            else g_rect(s, x, y, 13, 9, 1);
            for (j = 0; j < 7; j++)
                for (q = 0; q < 9; q++)
                    if (ic[j] >> (8 - q) & 1)
                        g_set(s, x + 2 + q, y + 1 + j, !on);
        } else if (st >= 0 && i >= 8 && i < 16 && i - 8 < c_mx_npage()) pl_page(s, x, y, i - 7, i - 8 == C.pl_pg);
        else pl_dotted(s, x, y, 9);
    }
}
static void draw_sv_pages(gfx *s)                                  /* the strip view's page list (34 D) */
{
    const int st = C.strk, np = c_sv_npage();
    const char *top = sxb_ok(st, C.pl_sx) ? sxb_dev(st, C.pl_sx)->name : SP_NAME[SP_RA + st];
    const char *nm = C.pl_sx == 0 ? "MIX" : C.pl_pg >= 0 && C.pl_pg < np ? sxb_dev(st, C.pl_sx)->page[C.pl_pg].name : "";
    int i;
    g_tiny(s, (129 - g_tinyw(top, 1)) / 2, 0, top, 1, 1);
    for (i = 0; i < 8; i++) {
        const int x = 1 + 16 * i;
        if (i)
            g_hl(s, x - 3, 12, 3, 1);
        if (i >= c_sx_pl_n(st)) {
            pl_dotted(s, x, 7, 11);
            continue;
        }
        { const int bx2 = c_sx_pl_box(st, i);
          pl_box9(s, x, bx2 == 0 ? PL_MIX[1] : bx2 == SXB_SEQ ? PL_SEQ9 : bx2 == SXB_MACS ? PL_MAC9 : sxb_mod(st, bx2) >= 0 ? PL_MOD9 : PL_FX[m_sx_kind(&P, st, bx2 - 1) % IN_N], bx2 == C.pl_sx); }     /* (SEQ first, MIX last: 241, 243) */
    }
    pl_name(s, nm);
    for (i = 0; i < 24; i++) {
        const int x = 1 + 16 * (i % 8), y = 37 + 9 * (i / 8);
        if (i < np) pl_page(s, x, y, i + 1, i == C.pl_pg);
        else pl_dotted(s, x, y, 9);
    }
}
static void draw_pages(gfx *s)
{
    if (C.pl_mix == 2) {
        draw_sv_pages(s);
        return;
    }
    if (C.pl_mix) {
        draw_mix_pages(s);
        return;
    }
    /* the kinds' signs, 9 by 7, the leftmost dot the highest bit */
    static const uint16_t IC[5][7] = { { 0x07C, 0x092, 0x111, 0x111, 0x101, 0x082, 0x07C }, { 0x1B6, 0x1B6, 0x000, 0x1B6, 0x1B6, 0x000, 0x1B6 }, { 0x060, 0x090, 0x108, 0x109, 0x009, 0x006, 0x000 },
                                       { 0x122, 0x091, 0x091, 0x091, 0x091, 0x091, 0x122 }, { 0x044, 0x04E, 0x0E4, 0x044, 0x044, 0x044, 0x044 } };
    const int t = C.pl_t, n = c_pl_npage(t, C.pl_dv), at = c_pl_row();
    const char *d = c_dev_at(t, C.pl_dv)->name, *p = c_pl_name(t, C.pl_dv, C.pl_pg);
    const int w = g_textw(p, 2);
    int i, j, q;
    g_tiny(s, (129 - g_tinyw(d, 1)) / 2, 0, d, 1, 1);
    for (i = 0; i < 8; i++) {
        const int x = 1 + 16 * i, on = i == at;
        const int dv = c_pl_place(i), kind = i >= 3 && i < 7 && dv >= 0 ? P.t[t].ins[DV_INS_SLOT(dv)] : -1;
        const uint16_t *ic = kind >= 0 ? PL_FX[kind < IN_N ? kind : 0] : IC[i < 3 ? i : i < 7 ? 3 : 4];
        if (i)
            g_hl(s, x - 3, 12, 3, 1);
        if (c_pl_place(i) < 0) {
            pl_dotted(s, x, 7, 11);
            continue;
        }
        if (on) g_fill(s, x, 7, 13, 11, 1);
        else g_rect(s, x, 7, 13, 11, 1);
        for (j = 0; j < 7; j++)
            for (q = 0; q < 9; q++)
                if (ic[j] >> (8 - q) & 1)
                    g_set(s, x + 2 + q, 9 + j, !on);
    }
    if (w > 126) {                                      /* too long: cut, and run along as a list's row is */
        const int over = w - 126;
        const uint32_t run = (uint32_t)over * 40u, u = (C.now - C.pl_at) % (2000u + run);
        g_text(s, 1 - (u < 1000u ? 0 : u < 1000u + run ? (int)((u - 1000u) / 40u) : over), 21, p, 1, 2);
    } else
        g_textc(s, 64, 21, p, 1, 2);
    for (i = 0; i < 24; i++) {
        const int x = 1 + 16 * (i % 8), y = 37 + 9 * (i / 8), on = i == C.pl_pg;
        char b[4];
        if (i >= n) {
            pl_dotted(s, x, y, 9);
            continue;
        }
        g_rect(s, x, y, 13, 9, 1);                      /* a page, its upper right corner folded */
        if (on) g_fill(s, x, y, 13, 9, 1);
        g_hl(s, x + (on ? 10 : 11), y, on ? 3 : 2, 0), g_set(s, x + 12, y + 1, 0);
        if (on) g_hl(s, x + 11, y + 1, 2, 0), g_set(s, x + 12, y + 2, 0);
        else g_set(s, x + 10, y + 1, 1), g_hl(s, x + 10, y + 2, 3, 1);
        snprintf(b, sizeof b, "%d", i + 1);
        g_tiny(s, x + (12 - g_tinyw(b, 1)) / 2, y + 2, b, !on, 1);
    }
}

static void draw_note(gfx *s)
{
    const int t = C.trk;
    const fd_dev *d = c_dev(t);
    if (!C.trig_view && !C.indev[t] && C.now < C.belt_until) {
        icon_fn ic[NCHAIN];                             /* every box rides the belt, MIX the last; PADS is not on it (Shift + Step 8) */
        uint8_t struck[NCHAIN];
        int ch[NCHAIN], n = c_chain(t, ch), i, sel = 1;
        for (i = 0; i < n; i++) {
            ic[i] = chain_icon(t, ch[i]), struck[i] = (uint8_t)c_dev_off(t, ch[i]);
            if (ch[i] == C.dev[t])
                sel = i;
        }
        belt(s, ic, n, sel, C.belt_off, d->name, struck);
        return;
    }
    if (c_nb()) {                                       /* BEND: the step's notes with their lines, or what plays (809) */
        c_nb_draw(s);
        corner(s);
        return;
    }
    if (held_step() >= 0 && (C.trig_view || !C.indev[t])) {   /* a step held: the screen is the step */
        draw_held(s, C.spage[t] * 16 + held_step());
        return;
    } else if (c_macs()) {
        draw_macros(s);
        if (C.now < C.pstrip_until) {
            int np;
            const int pg = c_mac_page(t, &np);
            page_strip(s, np, pg);
        }
        corner(s);
        return;
    } else if (C.trig_view) {                           /* TRIG, stayed after the step was let go */
        title_bar(s, "TRIG");
        icons_named(s, 9, 21);
    } else if (C.pads_view) {                           /* the pad layout's page: a layer, like a device's page */
        char b[24];
        snprintf(b, sizeof b, "PADS: %s", layout_name(t));
        title_bar(s, b);
        icons_named(s, 11, 27);
        return;
    } else if (!C.indev[t] && (C.dev[t] == DV_ADD || C.dev[t] == DV_MADD || C.dev[t] == DV_MODADD || (C.dev[t] == DV_SOUND && P.t[t].type == TY_EMPTY))) {     /* the +: nothing here yet to turn. A press lists the effects (left of the sound: the MIDI effects) */
        big(s, ic_add, 46, 8);
    } else if (C.dev[t] == DV_SEQ && c_tumbling(t)) {   /* TUMBLE under the wheel: the polygon has the screen; inside it, with its page's name */
        if (C.indev[t]) {
            draw_tumbler(s, 64, 26, 20);
            head_over(s, t);
            page_name(s, d->page[c_nb_page(d, C.page[t][DV_SEQ])].name, IN_Y);
        } else
            draw_tumbler(s, 64, 31, 29);
        corner(s);
        return;
    } else if (c_arp_front(t)) {
        draw_arp(s, t, DV_MFX_SLOT(C.dev[t]));
        if (c_arp_held() < 0)
            steps_tag(s, t);
        corner(s);
        return;
    } else if (c_mfx_front(t, MZ_CROOT) || c_mfx_front(t, MZ_RAKE) || c_mfx_front(t, MZ_GRIII) || c_mfx_front(t, MZ_HSCOPE)) {
        const int sl = DV_MFX_SLOT(C.dev[t]), kd = P.t[t].mfx[sl];
        if (kd == MZ_HSCOPE) draw_hscope(s, t, sl);
        else if (kd == MZ_CROOT) draw_croot(s, t, sl);
        else if (kd == MZ_RAKE) draw_rake(s, t, sl);
        else draw_griii(s, t, sl);
        steps_tag(s, t);                                /* (CHORALROOT and GRIII: RAKE and HARMONOSCOPE leave the clip its steps) */
        corner(s);
        return;
    } else if (DV_MOD_SLOT(C.dev[t]) >= 0 && !C.indev[t]) {
        draw_modz(s, t, DV_MOD_SLOT(C.dev[t]));          /* a modulator, at the chain: what it does, moving (docs/DEVICES-PLAN.md 1.2.2) */
        corner(s);
        return;
    } else if (DV_MFX_SLOT(C.dev[t]) >= 0 && P.t[t].mfx[DV_MFX_SLOT(C.dev[t])] == MZ_MONITOR && (!C.indev[t] || C.page[t][C.dev[t]] < 0)) {
        draw_monitor(s, t, DV_MFX_SLOT(C.dev[t]));      /* MONITOR, at the chain and its front: the notes sounding (docs/DEVICES-PLAN.md 2.6) */
        corner(s);
        return;
    } else if (c_ev_own(t) >= 0) {
        draw_ev_own(s, t, c_ev_own(t));
        head_over(s, t);
        corner(s);
        return;
    } else if (C.indev[t] && C.page[t][C.dev[t]] < 0) {
        if (P.t[t].type == TY_SYNTH && P.t[t].engine == EN_MULTI)
            draw_multi(s);
        else if (P.t[t].type == TY_SYNTH && P.t[t].engine == EN_ZONES)
            draw_zones(s);
        else if (P.t[t].type == TY_SYNTH && P.t[t].engine == EN_TONE)
            draw_tone(s);
        else if (P.t[t].type == TY_SYNTH && P.t[t].engine == EN_ELASTI)
            draw_elasti(s);
        else if (P.t[t].type == TY_SYNTH && P.t[t].engine == EN_STRUM)
            draw_strum(s);
        else if (P.t[t].type == TY_SYNTH && P.t[t].engine == EN_EVIL)
            draw_evil(s);
        else
            draw_front(s);
        head_over(s, t);
        return;
    } else {                                            /* a device, at the chain (its main page) or inside it (the page turned
                                                           to): the page has the screen (section 68). Only the sequencer's has
                                                           the steps along its bottom */
        dv_page(s, t, d, C.dev[t] == DV_SEQ && !c_tumbling(t) && P.t[t].type != TY_AUDIO);
        corner(s);
        return;
    }
    if (!c_tumbling(t) && P.t[t].type != TY_AUDIO)      /* (under TUMBLE, and on an audio track, the steps have no job: none are drawn) */
        steps_row(s, 53);
    corner(s);
}

/* Is the screen a rest view of Note Mode, with its pictograms and its name line? Then a touch is told there. */
static int note_rest(void)
{
    int i;
    if (C.mode != MODE_NOTE || C.mixer || C.ov || C.tset)
        return 0;
    if (C.loop_latch || (C.loop.down && C.loop.held && !Q.fill) || C.pop == POP_LOOP)
        return 0;
    if (C.copy.down || C.del.down || (C.mute.down && C.mute.held))
        return 0;
    if ((C.shift.down && C.shift.held) || (C.toggle.down && C.toggle.held))
        return 0;
    for (i = 0; i < 4; i++)
        if (C.trkb[i].down && C.trkb[i].held)
            return 0;
    return 1;
}

/* the pages' strip, while it shows: inside a device, after its page was turned (or the wheel came to either end) */
static void page_strip_now(gfx *s)
{
    const int t = C.trk, sl = DV_INS_SLOT(C.dev[t]), sc = sl >= 0 && P.t[t].ins[sl] == IN_SCOPE;
    if (C.indev[t] && C.now < (sc ? C.schead_until : C.pstrip_until))
        page_strip(s, c_dev(t)->npage, C.page[t][C.dev[t]]);
}
/* ------------------------------------------------------------------ the arranger on the Move (docs/mockups/arranger-move, M0-AUDIT 620)
 * Drawn as render/draw.py draws it: a header eight dots high in the small face (the playhead's place; the chosen row's clips over the
 * whole song, the bars on the pads framed), the loop on its dotted rule, then the pads' four rows, 12 dots high, each item a box with
 * its clip's name: a square left side with a tab four dots wide for the track's kind, a round right side */
#define ARR_TABW 4
static void arr_tab(gfx *s, int x, int y, int h, int kind, int v, int w)     /* kind: TY_* (a strip's clips are sound) */
{
    int i, j;
    for (j = 0; j < h; j++)
        for (i = 0; i < w; i++) {
            int on;
            if (kind == TY_KIT) on = (j % 3 != 2 && 0 < j && j < h - 1) || i == 0;
            else if (kind == TY_SAMPLER) on = (i + j) % 2 == 0 || i == 0;
            else if (kind == TY_AUDIO) on = i == 0 || i == 1 + (int)"\0\1\2\1"[j % 4];
            else if (kind == TY_EMPTY) on = i == 0 || i == w - 1 || j == 0 || j == h - 1;     /* no instrument: an outline (answer 1) */
            else on = 1;                                /* a synth: solid */
            if (on)
                g_set(s, x + i, y + j, v);
        }
}
static int arr_kind(int row) { return row >= FD_NT ? TY_AUDIO : P.t[row].type; }
static int arr_rnd(double v) { const double f = floor(v); return v - f == 0.5 ? ((long)f % 2 == 0 ? (int)f : (int)f + 1) : (int)lround(v); }     /* (as the mockup's drawing rounds: to even at a half) */
static double arr_xf(double t16) { return (t16 * 4 - c_arr_view()) * 8.0 / (double)c_arr_step(); }      /* (the view may be on its way: 802) */
static double arr_x(int t16) { return arr_xf(t16); }
static int arr_round(double v) { return (int)lround(v); }
static void arr_fitk(char *t, int w, int k)             /* a name cut to the letters that fit in w dots, in the face k times the small one */
{
    int n = (int)strlen(t);
    while (n && g_textw(t, k) > w) {
        t[--n] = 0;
        while (n && t[n - 1] == ' ')
            t[--n] = 0;
    }
}
static void arr_fit(char *t, int w) { arr_fitk(t, w, 1); }
static void arr_vname(int row, int clip, char *out, int cap)      /* a clip of a row, by name ("OWN CLIP", "CLIP 3" for one with none) */
{
    const fd_clip *k = &m_tclips(&P, row < FD_NT ? row : FD_NT + (row - FD_NT) % 3)[clip < 0 ? 0 : clip % FD_NCA];
    if (clip < 0) snprintf(out, (size_t)cap, "NEW");       /* sound arriving: it has its clip when it ends (624) */
    else if (k->name[0]) snprintf(out, (size_t)cap, "%.11s", k->name);
    else if (clip >= FD_NC) snprintf(out, (size_t)cap, "OWN CLIP");
    else snprintf(out, (size_t)cap, "CLIP %d", clip + 1);
}
/* a box in dots, one in three, from a to b - 2 across and h down, only as much of it as the screen has (657) */
static void arr_ghost(gfx *s, int a, int b, int y, int h)
{
    int i;
    for (i = a >= 0 ? a : a + (2 - a) / 3 * 3; i < b - 1 && i < GW; i += 3)
        g_set(s, i, y, 1), g_set(s, i, y + h - 1, 1);
    for (i = 0; i < h; i += 3)
        g_set(s, a, y + i, 1), g_set(s, b - 2, y + i, 1);
}
#define ARR_Y0 11                                       /* the pads' four rows: the first one's top, from one to the next, how high */
#define ARR_PITCH 13
#define ARR_RH 12
/* an item's box on its row; off: how far it still is from its place, on its way there (802). full: filled, its name and its kind's tab cut out of it, the tab one dot in, so that
 * its left side stays: cut out to the edge, the clip looked as if it began later than it does (802) */
static void arr_box(gfx *s, int row, const arr_vi *it, double off, int y, int full)
{
    const double a = arr_xf(it->at + off), b = arr_xf(it->at + it->len + off);
    const int rh = ARR_RH, xa = arr_round(a > -3 ? a : -3), xb = arr_round(b < 131 ? b : 131), away = c_arr_away(row), own = (it->flags & VI_OWN) != 0, w = xb - xa - 1;
    int j, k, tx;
    char nm[16];
    if (xb <= 0 || xa >= 128)
        return;
    g_fill(s, xa, y, w + 1, rh, 0);
    if (full)
        g_fill(s, xa, y, w, rh, 1);
    else if (away) {                                    /* it plays its session: the box in dots */
        g_dots(s, xa, y, w, 2), g_dots(s, xa, y + rh - 1, w, 2);
        for (k = 0; k < rh; k += 2)
            g_set(s, xa, y + k, 1), g_set(s, xa + w - 1, y + k, 1);
    } else
        g_rect(s, xa, y, w, rh, 1);
    g_set(s, xa + w - 1, y, 0), g_set(s, xa + w - 1, y + rh - 1, 0);     /* the right side round, the left square */
    if (own && xa + w <= 128 && w >= ARR_TABW + 6) {     /* a clip of its own: the top right corner folded (decided 10); in a box too narrow for both, the fold goes, then the tab (671) */
        const int ex = xa + w - 1;
        for (k = 0; k < 5; k++) {
            g_hl(s, ex - 4 + k, y + k, 5 - k, 0);
            g_hl(s, ex - 4, y + k, k + 1, !full);
        }
    }
    if (!away && xa >= 0 && w > ARR_TABW) {
        if (full) arr_tab(s, xa + 1, y + 1, rh - 2, arr_kind(row), 0, ARR_TABW - 1);
        else arr_tab(s, xa, y, rh, arr_kind(row), 1, ARR_TABW);
    }
    tx = (xa > 0 ? xa : 0) + (xa >= 0 ? ARR_TABW + 2 : 3);
    if (it->nm) snprintf(nm, sizeof nm, "%.11s", it->nm);      /* (a held clip's, whose own may be gone) */
    else arr_vname(it->row0, it->clip, nm, sizeof nm);
    arr_fit(nm, (xa + w < 128 ? xa + w : 128) - tx - (own ? 7 : 2));
    if (nm[0])
        g_text(s, tx, y + (rh - 7) / 2, nm, !full, 1);
    if (c_arr_muted(row))                               /* a muted row: dithered */
        for (j = 0; j < rh; j++)
            for (k = 0; k < w; k++)
                if ((k + j) % 2)
                    g_set(s, xa + k, y + j, 0);
}
static void arr_to_come(gfx *s, int at, int len, int y, const char *name)      /* a clip that would be laid there: dots, nothing else of the row under it (802, 805) */
{
    const int a = arr_round(arr_x(at)), b = arr_round(arr_x(at + len)), x = a > 0 ? a : 0, e = b < 128 ? b : 128;
    char nm[24];
    if (e <= x)
        return;
    g_fill(s, x, y, e - x - (b <= 128), ARR_RH, 0);
    arr_ghost(s, a, b, y, ARR_RH);
    snprintf(nm, sizeof nm, "%s", name);
    arr_fit(nm, e - x - 7);
    g_text(s, x + 4, y + 2, nm, 1, 1);
}
static int arr_full(int row, const arr_vi *it)          /* 1: filled: chosen, in the hand, arriving; what blinks now and then (802) */
{
    const int bl = c_arr_blink(row, it->at);
    return bl >= 0 ? bl : (it->flags & (VI_SEL | VI_REC | VI_HELD)) != 0;
}
static void arr_grid(gfx *s)
{
    arr_vi v[FD_NARR * 2];
    char nm[24];
    int r, i, n, cr, at, len;
    for (r = 0; r < 4; r++) {
        const int row = C.arr_row + r, y = ARR_Y0 + r * ARR_PITCH;
        const arr_mk *g;
        if (row > FD_NT + 2)
            continue;
        n = c_arr_items(row, v, FD_NARR * 2);
        if (c_arr_laying(&cr, &at, &len, nm, sizeof nm) && cr == row)      /* (what a clip about to be laid would cover, shown covered) */
            c_arr_cover(v, n, at, at + len);
        if (row == c_arr_front()) g_hl(s, 0, y + ARR_RH / 2, 128, 1);       /* the chosen row (or the one a held clip is on): a whole line; the others dots */
        else g_dots(s, 0, y + ARR_RH / 2, 128, 8);
        for (i = c_arr_gone(row, &g); i-- > 0;)         /* what is gone, for as long as the message says so (802) */
            arr_ghost(s, arr_round(arr_x(g[i].at)), arr_round(arr_x(g[i].at + g[i].len)), y, ARR_RH);
        for (i = 0; i < n; i++)
            if (!(v[i].flags & VI_GHOST) && v[i].len > 0)
                arr_box(s, row, &v[i], c_arr_slid(row, v[i].at), y, arr_full(row, &v[i]));
        for (i = 0; i < n; i++)
            if (v[i].flags & VI_GHOST)                  /* where a held item was */
                arr_ghost(s, arr_round(arr_x(v[i].at)), arr_round(arr_x(v[i].at + v[i].len)), y, ARR_RH);
        if (c_rn_clip(&cr, &at, &len, nm, sizeof nm) && cr == row)     /* RENDER's, while its track is picked (805) */
            arr_to_come(s, at, len, y, nm);
        if (c_arr_laying(&cr, &at, &len, nm, sizeof nm) && cr == row)      /* an empty pad's, while it is held (its name is in the line over it) */
            arr_to_come(s, at, len, y, "");
    }
}
static void arr_front(gfx *s)                           /* once more, in front of the playhead and the dashed lines, which would cut it in two: what is in the hand, and what blinks (802) */
{
    arr_vi v[FD_NARR * 2];
    int r, i;
    if (!c_arr_would() && !c_arr_marked())
        return;
    for (r = 0; r < 4 && C.arr_row + r <= FD_NT + 2; r++) {
        const int row = C.arr_row + r, n = c_arr_items(row, v, FD_NARR * 2);
        for (i = 0; i < n; i++)
            if (!(v[i].flags & VI_GHOST) && ((v[i].flags & VI_HELD) || c_arr_flash(row, v[i].at)))
                arr_box(s, row, &v[i], 0, ARR_Y0 + r * ARR_PITCH, arr_full(row, &v[i]));
    }
}
static void arr_dash(gfx *s, int at)                    /* a dashed line through the rows: where bars go in or out, where a paste goes (802 to 804) */
{
    const int x = arr_round(arr_x(at));
    int y;
    if (x < 0 || x > 127)
        return;
    g_vl(s, x - 1, 10, 54, 0), g_vl(s, x + 1, 10, 54, 0);
    for (y = 10; y < 64; y++)
        g_set(s, x, y, y % 5 < 3);
}
static void arr_bars(gfx *s)                            /* bars going in: the place they take, empty; going out: hatched, their clips still to be seen (803) */
{
    int a, n, x, y, e;
    if (c_arr_gap(&a, &n)) {
        x = arr_round(arr_x(a)), e = arr_round(arr_x(a + n)), x = x > 0 ? x : 0, e = e < 128 ? e : 128;
        if (e > x)
            g_fill(s, x, 10, e - x, 54, 0);
    }
    if (c_arr_cutting(&a, &n)) {
        const int x0 = arr_round(arr_x(a)), x1 = arr_round(arr_x(a + n));
        for (y = 10; y < 64; y++)
            for (x = x0 > 0 ? x0 : 0; x < x1 && x < 128; x++) {
                const int k = (x + y) % 8;
                if (k == 0) g_set(s, x, y, 1);
                else if (k == 1 || k == 7) g_set(s, x, y, 0);
            }
    }
    for (x = 0; c_arr_dash(x, &a); x++)
        arr_dash(s, a);
}
/* the line over the clips, in the face of their names: at the left what, at the right which or where. done: filled, it has been done; else what is in the hand would do it (802).
 * cut: the right one is cut to what fits; else it is left off where it does not */
static void arr_line(gfx *s, const char *what, const char *who, int done, int cut)
{
    char a[40], b[40];
    int w;
    snprintf(a, sizeof a, "%s", what), snprintf(b, sizeof b, "%s", who);
    arr_fit(a, 124);
    if (!cut && g_textw(b, 1) > 118 - g_textw(a, 1)) b[0] = 0;
    arr_fit(b, 118 - g_textw(a, 1));
    w = g_textw(b, 1);
    if (done)
        g_fill(s, 0, 0, 128, 10, 0), g_fill(s, 0, 0, 128, 9, 1);
    else {                                              /* (no dots of the rule right under the letters) */
        g_hl(s, 0, 7, g_textw(a, 1) + 2, 0);
        if (w) g_hl(s, 126 - w, 7, w + 2, 0);
    }
    g_text(s, done ? 2 : 1, done, a, !done, 1);
    if (w) g_text(s, (done ? 126 : 127) - w, done, b, !done, 1);
}
/* the line at rest: the playhead's place, and the chosen row's clips over the whole song. where, rowname: a clip in the hand (802): where it would start, or how long it would be,
 * and its row; the small map is its row's then */
static void arr_header(gfx *s, const char *where, const char *rowname)
{
    const int x0 = 77, row = c_arr_front();
    arr_vi v[FD_NARR * 2];
    const int nv = c_arr_items(row, v, FD_NARR * 2);
    const double view = c_arr_view();
    double f;
    char b[16];
    int i, a, e, p, j, nreal = 0, sl = c_arr_songlen();
    if (where) {
        const int w = g_textw(rowname, 1);
        g_hl(s, 0, 7, g_textw(where, 1) + 2, 0), g_hl(s, 60, 7, 14, 0);
        g_text(s, 1, 0, where, 1, 1), g_text(s, 73 - w, 0, rowname, 1, 1);
    } else {
        if (C.now < C.arr_tag_until) snprintf(b, sizeof b, "%s", C.arr_tag);     /* a chosen item's name, for a second */
        else if (P.tsec) c_arr_clock(Q.apos, 0, b, sizeof b);     /* TIME at seconds: 0:11 */
        else snprintf(b, sizeof b, "%d.%d", Q.apos / 16 + 1, Q.apos % 16 / 4 + 1);
        g_tiny(s, 1, 1, b, 1, 1);
    }
    for (i = 0; i < nv; i++)                            /* (what is shown as it would be can go past the song's end) */
        if (!(v[i].flags & VI_GHOST) && v[i].at + v[i].len > sl)
            sl = v[i].at + v[i].len;
    f = 50.0 / (double)sl;
    for (i = 0; i < nv; i++) {                          /* the row's clips over the whole song */
        if (v[i].flags & VI_GHOST)
            continue;
        nreal++;
        a = x0 + (int)(v[i].at * f), e = x0 + (int)((v[i].at + v[i].len) * f);
        g_fill(s, a, 2, e - a - 1 > 1 ? e - a - 1 : 1, 3, 1);
    }
    if (!nreal)
        g_hl(s, x0, 3, 50, 1);
    a = x0 + (int)(view / 4.0 * f), e = x0 + ((int)((view + 16 * c_arr_step()) / 4.0 * f) < 50 ? (int)((view + 16 * c_arr_step()) / 4.0 * f) : 50);
    a = a > x0 + 47 ? x0 + 47 : a;
    if (e < a + 3)
        e = a + 3;
    g_hl(s, a - 1, 0, e - a + 2, 1), g_hl(s, a - 1, 6, e - a + 2, 1), g_vl(s, a - 1, 0, 7, 1), g_vl(s, e, 0, 7, 1);     /* the bars on the pads: a frame */
    p = x0 + ((int)(Q.apos * f) < 49 ? (int)(Q.apos * f) : 49);
    for (j = 0; j < 7; j++)
        g_set(s, p, j, j == 0 || j == 1 || j == 5 || j == 6 ? 1 : !g_get(s, p, j));
}
static void arr_rule(gfx *s, int y)                     /* the loop on the rule: solid while on, dashes while off; as it would be while bars go in (803, 804) */
{
    int a, b, i, la, ln;
    const int on = c_arr_loop(&la, &ln);
    if (!ln)
        return;
    a = (int)arr_x(la), b = (int)arr_x(la + ln);
    a = a > 0 ? a : 0, b = b < 128 ? b : 128;
    if (b <= a)
        return;
    if (on) {
        g_fill(s, a, y, b - a, 2, 1);
        g_vl(s, a, y, 3, 1), g_vl(s, b - 1, y, 3, 1);
    } else {
        g_hl(s, a, y, b - a, 0);
        for (i = a; i < b - 1; i += 4)
            g_hl(s, i, y, 2, 1);
        g_vl(s, a, y - 1, 3, 1), g_vl(s, b - 1, y - 1, 3, 1);
    }
}
static void arr_play(gfx *s, int y)                     /* the playhead: a solid line in front (decided 9), its head while the song plays */
{
    const int x = (int)arr_x(Q.apos);
    int k;
    if (x < 0 || x >= 128)
        return;
    g_vl(s, x - 1, y + 3, 64 - y, 0), g_vl(s, x + 1, y + 3, 64 - y, 0);
    g_vl(s, x, y, 64 - y, 1);
    if (Q.playing)
        for (k = 0; k < 4; k++)
            g_hl(s, x - 3 + k, y - 1 + k, 7 - 2 * k, 1);
}
/* a lane's points where several stand in one column of dots: its first, its lowest, its highest and its last, in their order, which draw the same line (decided
 * 24: the shape is all the points', 673). How many are left: five hundred at the most */
static int arr_lane_thin(const arr_lane_view *w, int *at, float *v)
{
    const int n = w->n;
    int i, j, k, m = 0;
    for (i = 0; i < n; i = j) {
        const double x = arr_x(w->at[i]);
        int lo = i, hi = i;
        for (j = i + 1; j < n && x >= 0 && x < 128 && (int)arr_x(w->at[j]) == (int)x; j++)
            lo = w->v[j] < w->v[lo] ? j : lo, hi = w->v[j] > w->v[hi] ? j : hi;
        for (k = i; k < j; k++)
            if (k == i || k == lo || k == hi || k == j - 1)
                at[m] = w->at[k], v[m++] = w->v[k];
    }
    return m;
}
/* one lane of the chosen row, large: its points over the pads' bars, a line from each to the next (a value in steps held to it), the
 * held step's point solid (623) */
static void draw_arr_lane(gfx *s)
{
    const int y0 = 20, y1 = 60;
    const arr_lane_view *w = c_arr_lane_now();
    const arr_lane l = w->l;
    static int at[FD_NAPT];
    static float v[FD_NAPT];
    int n, i, j, py;
    double px = 0;
    n = arr_lane_thin(w, at, v);
    g_text(s, 0, 0, l.name, 1, 2);
    for (i = 0; i <= 16; i += 4)
        for (j = 0; j < y1 - y0 + 1; j += 4)
            g_set(s, i * 8 > 127 ? 127 : i * 8, y0 + j, 1);
#define LY(q) (y1 - (int)((q) * (float)(y1 - y0) + 0.001f))
    py = n ? LY(v[0]) : 0;
    for (i = 0; i <= n && n; i++) {                     /* (the last goes on level to the edge; one past an edge meets it where its line does) */
        double x = i < n ? arr_x(at[i]) : 127;
        int y = i < n ? LY(v[i]) : py;
        if (i < n && x < 0) {
            px = x, py = y;
            continue;
        }
        if (px < 0) {
            if (!l.jump && i < n) py = (int)lround(py + (y - py) * (0 - px) / (x - px));
            px = 0;
        }
        if (x > 127) {
            if (!l.jump && i < n && x > px) y = (int)lround(py + (y - py) * (127 - px) / (x - px));
            x = 127;
        }
        if (l.jump && i < n) {
            g_line(s, arr_rnd(px), py, arr_rnd(x), py, 1), g_line(s, arr_rnd(px), py + 1, arr_rnd(x), py + 1, 1);
            if (arr_x(at[i]) <= 127) g_line(s, arr_rnd(x), py, arr_rnd(x), y, 1);
            else y = py;
        } else if (arr_rnd(px) == arr_rnd(x))
            g_vl(s, arr_rnd(x), py < y ? py : y, abs(y - py) + 2, 1);     /* (the same two lines, both in one column) */
        else
            g_line(s, arr_rnd(px), py, arr_rnd(x), y, 1), g_line(s, arr_rnd(px), py + 1, arr_rnd(x), y + 1, 1);
        px = x, py = y;
    }
    for (i = 0; i < n; i++) {
        const int x = (int)arr_x(at[i]), y = LY(v[i]), st = c_arr_step(), hs = C.ln_hs >= 0 && at[i] * 4 >= C.arr_at + C.ln_hs * st && at[i] * 4 < C.arr_at + (C.ln_hs + 1) * st, r = hs ? 4 : 2;
        if (arr_x(at[i]) < 0 || x > 127)
            continue;
        if (!hs && i > 0 && i < n - 1 && arr_x(at[i]) - arr_x(at[i - 1]) < 6 && arr_x(at[i + 1]) - arr_x(at[i]) < 6)      /* (points crowded on both sides, a bent ramp's: the line is their picture) */
            continue;
        g_fill(s, x - r, y - r, 2 * r + 1, 2 * r + 1, 1);
        if (!hs)
            g_fill(s, x - 1, y - 1, 3, 3, 0);
    }
#undef LY
    arr_play(s, 16);
}
static void draw_arr(gfx *s)
{
    char l[32], r[32];
    const int in_hand = c_arr_words2(l, r, sizeof l);
    arr_grid(s);
    arr_bars(s);
    g_fill(s, 0, 0, 128, 10, 0);
    g_dots(s, 0, 7, 128, 2);
    if (in_hand == 1) arr_line(s, l, r, 0, 1);
    else arr_header(s, in_hand ? l : 0, r);
    arr_rule(s, 7);
    arr_play(s, 7);
    arr_front(s);
}
/* the whole song, all eleven rows, k dots a row, the part on the pads framed */
static void arr_minimap(gfx *s, int x, int w, int y, int k)
{
    const double f = (double)w / (double)c_arr_songlen();
    int r, i, a, b, j;
    for (r = 0; r < FD_NT + 3; r++) {
        const fd_tline *tl = c_arr_tl(r);
        for (i = 0; i < tl->na; i++) {
            a = x + (int)(tl->arr[i].at * f), b = x + (int)((tl->arr[i].at + tl->arr[i].len) * f);
            g_fill(s, a, y + r * k, b - a - 1 > 1 ? b - a - 1 : 1, k - 1 > 1 ? k - 1 : 1, 1);
        }
    }
    a = x + (int)(C.arr_at / 4.0 * f), b = x + (int)((C.arr_at + 16 * c_arr_step()) / 4.0 * f);
    a = a > x ? a : x;
    b = b > a + 4 ? b : a + 4;
    b = b < x + w ? b : x + w;
    g_vl(s, a - 1, y - 1, 11 * k + 2, 1), g_vl(s, b, y - 1, 11 * k + 2, 1);
    g_hl(s, a - 1, y - 1, b - a + 2, 1), g_hl(s, a - 1, y + 11 * k, b - a + 2, 1);
    if (k > 1) {
        const int px = x + (int)(Q.apos * f);
        for (j = 0; j < 11 * k; j++)
            g_set(s, px, y + j, j % 2);
    }
}
static void draw_arr_pages(gfx *s)                      /* Loop held: the song whole, its bars on the pads in words */
{
    char b[16];
    const int st = c_arr_step(), a = C.arr_at / 64 + 1, e = (C.arr_at + 16 * st - 1) / 64 + 1;
    if (P.tsec) {
        char x[8], y[8];
        c_arr_clock(C.arr_at / 4, 0, x, sizeof x), c_arr_clock((C.arr_at + 16 * st) / 4, 0, y, sizeof y);
        snprintf(b, sizeof b, "%s-%s", x, y);
        g_text(s, 0, 0, g_textw(b, 2) > 127 ? x : b, 1, 2);     /* (no room for both: where it starts; the map under it shows how far it goes, 670) */
        arr_minimap(s, 1, 125, 19, 4);
        return;
    }
    if (e > a) {
        snprintf(b, sizeof b, "BARS %d-%d", a, e);
        if (g_textw(b, 2) > 127)                        /* (no room for the word: decided 23, 670) */
            snprintf(b, sizeof b, "%d-%d", a, e);
    }
    else snprintf(b, sizeof b, "BAR %d", a);
    g_text(s, 0, 0, b, 1, 2);
    arr_minimap(s, 1, 125, 19, 4);
}
static void arr_ring(gfx *s, int cx, int cy, int r)    /* a ring as the mockup draws one: a polygon of r * 8 sides */
{
    const int n = r * 8 > 12 ? r * 8 : 12;
    int i;
    for (i = 0; i < n; i++) {
        const double a0 = 2 * M_PI * i / n, a1 = 2 * M_PI * (i + 1) / n;
        g_line(s, arr_rnd(cx + r * cos(a0)), arr_rnd(cy + r * sin(a0)), arr_rnd(cx + r * cos(a1)), arr_rnd(cy + r * sin(a1)), 1);
    }
}
static void arr_bars_under(gfx *s)                      /* a ruler under a card's picture, a long mark a bar */
{
    int i;
    g_hl(s, 0, 45, 128, 1);
    for (i = 0; i < 128; i += 8)
        g_vl(s, i, 45 - (i % 32 == 0 ? 5 : 2), i % 32 == 0 ? 5 : 2, 1);
}
static void arr_pic(gfx *s, int pic)
{
    int i;
    if (pic == AC_TEMPO) {                              /* a metronome, its arm leaning */
        g_line(s, 50, 44, 58, 16, 1), g_line(s, 78, 44, 70, 16, 1), g_hl(s, 58, 16, 13, 1), g_hl(s, 48, 44, 33, 1);
        g_line(s, 64, 40, 76, 20, 1), g_line(s, 65, 40, 77, 20, 1);
        g_fill(s, 73, 24, 4, 3, 1);
    } else if (pic == AC_ZOOM) {                        /* a pad over its two steps, with the bar lines that fall in it */
        const int n = C.arr_zoom <= AZ_1 ? 8 >> C.arr_zoom : 1;
        g_rect(s, 24, 18, 80, 16, 1);
        for (i = 1; i < n; i++) {
            int j;
            for (j = 0; j < 12; j += 2)
                g_set(s, 24 + i * 80 / n, 20 + j, 1);
        }
        arr_ring(s, 44, 41, 4), arr_ring(s, 84, 41, 4);
    } else if (pic == AC_LANE) {                        /* a lane's line and a point on it */
        static const int L[4][4] = { { 0, 22, 24, 22 }, { 24, 22, 56, 36 }, { 56, 36, 104, 25 }, { 104, 25, 127, 25 } };
        arr_bars_under(s);
        for (i = 0; i < 4; i++)
            g_line(s, L[i][0], L[i][1], L[i][2], L[i][3], 1), g_line(s, L[i][0], L[i][1] + 1, L[i][2], L[i][3] + 1, 1);
        g_fill(s, 52, 32, 9, 9, 1);
    } else if (pic == AC_BEND) {                        /* the ramp between its two points as BEND bends it, the straight one in dots */
        const double pw = pow(4.0, -C.rp_bend / 100.0);
        double x0 = 14, yp = 38;
        arr_bars_under(s);
        for (i = 1; i <= 48; i++) {
            const double t = i / 48.0, x = 14 + (int)(98 * t), y = arr_rnd(38 - 20 * pow(t, pw));
            g_line(s, (int)x0, (int)yp, (int)x, (int)y, 1), g_line(s, (int)x0, (int)yp + 1, (int)x, (int)y + 1, 1);
            x0 = x, yp = y;
        }
        g_fill(s, 12, 36, 5, 5, 1), g_fill(s, 110, 16, 5, 5, 1);
        g_dots(s, 14, 38, 98, 4);
    }
}
static void draw_arr_card(gfx *s)                       /* the card: its name, its picture, its value in the white strip */
{
    char nm[16];
    snprintf(nm, sizeof nm, "%s", C.arr_card[0]);
    arr_fitk(nm, 126, 2);                               /* (a clip's name of eleven letters: cut, never smaller: decided 15 and 23, 670) */
    g_text(s, 1, 0, nm, 1, 2);
    arr_pic(s, C.arr_card[2][0]);
    g_fill(s, 0, 48, 128, 16, 1);
    g_textc(s, 64, 49, C.arr_card[1], 0, 2);
}
static void ic_arr(gfx *s, int x, int y)                /* ARRANGE on Session Mode's belt: rows of clips along a ruler */
{
    g_fill(s, x, y, 8, 4, 1), g_fill(s, x + 9, y, 9, 4, 1);
    g_fill(s, x + 4, y + 5, 9, 4, 1);
    g_fill(s, x, y + 10, 5, 4, 1), g_fill(s, x + 10, y + 10, 8, 4, 1);
    g_hl(s, x, y + 16, 18, 1), g_vl(s, x + 6, y + 14, 4, 1);
}

void ui_draw(gfx *s, uint32_t now)
{
    int i;
    const int rest = note_rest();
    (void)now;
    g_clear(s);
    if (q_counting()) {                                 /* a count-in (docs/M0-AUDIT.md 100): the beats to come, the whole screen; a box a beat below */
        const int left = q_counting(), in_bar = (left - 1) % 4 + 1;
        char b[4];
        snprintf(b, sizeof b, "%d", in_bar);
        g_textc(s, 64, 6, b, 1, 4);
        for (i = 0; i < 4; i++) {
            if (i < 4 - in_bar + 1) g_fill(s, 26 + i * 20, 50, 16, 10, 1);
            else g_rect(s, 26 + i * 20, 50, 16, 10, 1);
        }
        return;
    }
    if (C.now < C.toast_until && c_arr_plain()) {       /* in the arranger a message covers nothing: a filled strip over the clips (802) */
        if (c_arr_laning()) draw_arr_lane(s), g_fill(s, 0, 0, 128, 15, 0);
        else draw_arr(s);
        arr_line(s, C.toast[0], C.toast[1], 1, C.toast_cut);
        return;
    }
    if (C.now < C.toast_until) {                        /* a message: the whole screen for a second */
        if (C.toast[1][0]) {
            /* both lines in one size: the small one for both if either is too long for the large (the owner's rule for a menu's rows, docs/M0-AUDIT.md 94) */
            const int k = g_textw(C.toast[0], 2) > 124 || g_textw(C.toast[1], 2) > 124 ? 1 : 2;
            g_textc(s, 64, k == 2 ? 14 : 20, C.toast[0], 1, k);
            g_textc(s, 64, k == 2 ? 34 : 34, C.toast[1], 1, k);
        } else
            g_textc(s, 64, 24, C.toast[0], 1, 2);
        return;
    }
    if (C.ov == OV_TEMPO) {
        char b[12];
        LG(s, 2, 2, "TEMPO");
        snprintf(b, sizeof b, "%.1f", (double)P.bpm);
        big_value(s, b, "BPM", 126);
        touch_bar(s, (P.bpm - 40) / 200, -1, -1);
        return;
    }
    if (C.ov) {                                         /* every list is drawn as the sound browser is (docs/M0-AUDIT.md 89) */
        if (C.ov == OV_LAYOUT && C.pop == POP_ENC && draw_enc(s)) ;      /* PAD BEND or BEND RANGE in the hand: its card (793) */
        else if (C.ov == OV_LAYOUT) draw_layout(s);
        else if (C.ov == OV_NAME) draw_name(s);
        else if (C.ov == OV_PAGES && c_pl_pinned() && C.pop == POP_ENC && draw_enc(s)) ;     /* pinned: a knob's card while the hand is on it, then the list */
        else if (C.ov == OV_PAGES) draw_pages(s);
        else draw_browse(s);
        return;
    }
    if (C.tset) {                                       /* the track's settings: a page of knobs, over any view */
        char b[24];
        if (C.pop == POP_ENC && draw_enc(s))            /* a knob of it touched or turned: its card, as on any page (docs/M0-AUDIT.md 92: it showed nothing) */
            return;
        snprintf(b, sizeof b, "TRACK %d: SETTINGS", C.trk + 1);
        title_bar(s, b);
        icons_named(s, 11, 27);
        return;
    }
    if (C.now < C.tpop_until) {                         /* a track chosen: the popup, for a second */
        track_pop(s, C.tpop_trk);
        return;
    }
    if (bk_card(s) || rx_card(s))                       /* BRACKISH's DICE or NUDGE: what came up (760); BAD RECEPTION's, and a kept pad held (808) */
        return;
    if (C.pop == POP_ENC && C.now < C.pflash_until && C.mode == MODE_NOTE && C.indev[C.trk]) {
        page_flash(s);                                  /* the wheel turned under a touched knob: the page, briefly */
        page_strip_now(s);
        return;
    }
    if (C.pop == POP_ARR && c_arr() && C.arr_card[2][0] != AC_TWO) {      /* an arranger's knob: its card (620); a clip's and the loop's in the line over the clips (802) */
        draw_arr_card(s);
        return;
    }
    if (C.pop == POP_ENC && draw_enc(s))                /* a knob touched or turned: the card, anywhere */
        return;
    if (C.pop == POP_LAYER && draw_layers(s))           /* a press among the chosen pad's layers: the pad's layers, for a moment */
        return;
    if (C.pop == POP_CLIP && C.mode == MODE_NOTE) {     /* a clip chosen in Note Mode: the track's clips, for a moment */
        draw_clip_pop(s);
        return;
    }
    if (C.pop == POP_TEXT && !(rest && held_step() >= 0)) {
        const int lt = !strncmp(C.pop_label, "TRACK ", 6) ? atoi(C.pop_label + 6) - 1 : -1;   /* a track's level */
        if (lt >= 0 && lt < FD_NT)
            level_meter(s, lt, C.pop_v);
        LG(s, 2, 2, C.pop_label);
        big_value(s, C.pop_num, C.pop_unit, lt >= 0 && lt < FD_NT ? 110 : 126);
        touch_bar(s, C.pop_v, -1, -1);
        return;
    }
    if (draw_rx_scene(s))                               /* (a scene for a station has it as well, under the same two: 808) */
        return;
    if (C.sampling) {                                   /* Sampling Mode has the screen (under a message and the volume's card) */
        draw_sampling(s);
        corner(s);
        return;
    }
    if (C.grab) {
        draw_grab(s);
        return;
    }
    if (C.pop == POP_LOOP || (C.mode == MODE_NOTE && (C.loop_latch || (C.loop.down && C.loop.held && !Q.fill)))) {
        draw_loop(s);
        corner(s);
        return;
    }
    if (C.copy.down && !c_arr_plain()) { draw_mod(s, 0); return; }        /* no click of their own: their mark comes at the press; in the arranger the clips stay to be seen (802) */
    if (C.del.down && !c_arr_plain()) { draw_mod(s, 1); return; }
    if (C.mute.down && C.mute.held) { draw_mod(s, 2); return; }
    /* Shift held draws nothing of its own: the step icons are printed and lit on the surface. The corner says it. */
    for (i = 0; i < 4 && C.mode == MODE_NOTE && !c_sview(); i++)     /* (among the returns a button is a return's: no track's popup, BETA-18-REVIEW B7, 295) */
        if (C.trkb[i].down && C.trkb[i].held) {         /* a track button held: the track popup */
            track_pop(s, C.bank * 4 + i);
            return;
        }
    if (C.mapv && c_sx_strip() >= 0 && (C.mode == MODE_SESSION || C.mixer) && !c_held_steps(0)) {     /* a return's mapping from its mixer page: drawn there as among the returns (BETA-18-REVIEW B5, 293) */
        draw_map(s);
        return;
    }
    if (C.mode == MODE_SESSION || C.mixer) {
        if (C.now < C.sbelt_until) {
            static const icon_fn RET[3] = { ic_delay, ic_reverb, ic_chorus };       /* a return's box is the effect it holds */
            icon_fn ic[SP_N + 1] = { ic_arr, ic_clip, ic_track, ic_level, ic_pan, ic_send1, ic_send2, 0, 0, ic_master };
            const int sess = C.mode == MODE_SESSION && !C.mixer;      /* (ARRANGE: Session Mode's belt only, before SESSION: 620) */
            ic[1 + SP_RA] = P.ret_ins[0] ? fx_icon(P.ret_ins[0]) : RET[P.ret[0] % 3], ic[1 + SP_RB] = P.ret_ins[1] ? fx_icon(P.ret_ins[1]) : RET[P.ret[1] % 3];
            belt(s, ic + !sess, SP_N + sess, sess && C.sarr ? 0 : C.spg + sess, C.sbelt_off, sess && C.sarr ? "ARRANGE" : SP_NAME[C.spg], 0);
            if (C.spg >= SP_TRACK && !(sess && C.sarr)) {   /* which page of the mixer it is, right of its name (docs/mockups/move-screen 21) */
                char b[12];
                snprintf(b, sizeof b, "%d", C.spg - SP_TRACK + 1);
                page_icon(s, 127 - g_tinyw(b, 1) - 6, 55, 1);
                g_tiny(s, 127 - g_tinyw(b, 1), 55, b, 1, 1);
            }
        } else if (c_arr_pages()) {                     /* the arranger, Loop held: the song whole (620) */
            draw_arr_pages(s);
        } else if (c_arr_laning()) {                    /* its chosen row's lanes (623) */
            draw_arr_lane(s);
        } else if (c_arr()) {                           /* the arranger at rest (620) */
            draw_arr(s);
        } else {
            draw_session(s);
            corner(s);
        }
        return;
    }
    if (C.mapv && (C.indev[C.trk] || c_sx_strip() >= 0) && !c_held_steps(0)) {     /* (a strip's mapping too, 251) */
        draw_map(s);
        return;
    }
    if (c_sview()) {                                    /* the returns and the master, as a track (docs/mockups/move-screen 34 D) */
        if (held_step() >= 0 && (c_sx_trig() || C.sxin[C.strk] != 2))     /* a step held: the screen is the step, as a track's (273) */
            draw_held(s, C.spage[c_lo()] * 16 + held_step());
        else
            draw_strip(s, C.strk);
        return;
    }
    draw_note(s);
    if (!C.trig_view && !C.pads_view && held_step() < 0)
        page_strip_now(s);
}

/* ------------------------------------------------------------------ the page in words */
static void steps_said(char *out, int cap, int t)       /* after a view's own words: the steps are its device's, while they are (docs/mockups/move-screen 13) */
{
    const size_t n = strlen(out);
    if (c_steps_own(t))
        snprintf(out + n, (size_t)cap - n, ". The steps are %s's", !strcmp(c_dev(t)->name, "ARP") ? "ARP" : c_dev(t)->say);
}
void ui_words(char *out, int cap)
{
    const int t = C.trk;
    const fd_track *k = &P.t[t];
    const fd_dev *d = c_dev(t);
    char b[128], f[48];                                 /* (b: eight of BRACKISH's notes said whole, "Shake tank 1, .." 762) */
    int hs[16];
    if (C.ov == OV_TEMPO) { snprintf(out, (size_t)cap, "Tempo: %.1f", (double)P.bpm); return; }
    if (c_sx_trig() && !C.ov) { snprintf(out, (size_t)cap, "%s, trig page", SP_SAY_STRIP(c_lo() - FD_NT)); return; }     /* a strip's, as a track's (256) */
    if (c_lo() >= FD_NT && !C.ov && c_held_steps(hs)) { /* a return's held step, wherever its steps are shown (among the returns, a return's page of the mixer in
                                                         * either mode, inside its chain or an effect's page): said as a track's held step is; it holds no notes,
                                                         * so ON or EMPTY and its locks (BETA-18-REVIEW B3, 291; BETA-18-REVIEW-2 S1, docs/M0-AUDIT.md 311) */
        const int nl = m_step_locks(c_clip(), hs[0]);
        step_facts(c_clip(), hs[0], f, sizeof f);
        snprintf(out, (size_t)cap, "Step %d: %s%s%.0d%s %s", hs[0] % 16 + 1, c_step_on(c_lo(), c_clip(), hs[0]) ? "ON" : "EMPTY", nl ? ", " : "", nl, nl ? (nl == 1 ? " LOCK" : " LOCKS") : "", f);
        return;
    }
    if (c_sx_strip() >= 0 && !C.ov && C.sxin[c_sx_strip()] == 2 && C.sxsel[c_sx_strip()] == SXB_MACS) {     /* its MACROS' page (248) */
        const int st = c_sx_strip(), pg = C.sxmacpg[st], nm = P.sxm[st].nmac;
        snprintf(out, (size_t)cap, "%s, macros %d to %d of %d. Each knob is a macro, and moves every value it holds. Shift and a press of an effect or the mix maps its values to them",
                 SP_SAY_STRIP(st), pg * 8 + 1, nm < pg * 8 + 8 ? nm : pg * 8 + 8, nm);
        return;
    }
    if (c_sx_strip() >= 0 && !C.ov && C.sxin[c_sx_strip()] == 2 && sxb_mod(c_sx_strip(), C.sxsel[c_sx_strip()]) >= 0) {     /* a modulator's page (248) */
        const int st = c_sx_strip(), at = sxb_mod(st, C.sxsel[st]);
        const fd_dev *d2 = sxb_dev(st, C.sxsel[st]);
        const int pg = C.sxmpg[st][at] < d2->npage ? C.sxmpg[st][at] : 0;
        int n2 = 0, i2;
        for (i2 = 0; i2 < P.sxm[st].nmap; i2++)
            n2 += P.sxm[st].map[i2].layer == ML_MOD && P.sxm[st].map[i2].src == at;
        snprintf(out, (size_t)cap, "%s, modulator %d of %d, %s%s, page %d of %d, %s. %s", SP_SAY_STRIP(st), at + 1, mm_mod_n(&P.sxm[st]), d2->say, P.sxm[st].modoff >> at & 1 ? ", off" : "",
                 pg + 1, d2->npage, d2->npage ? d2->page[pg].name : "", n2 ? "" : "It moves nothing yet. Back, then Shift and a press of it: MAP");
        return;
    }
    if (c_sx_strip() >= 0 && !C.ov && C.sxin[c_sx_strip()] == 2 && C.sxsel[c_sx_strip()] == SXB_SEQ) {     /* its SEQ's page (243) */
        const int st = c_sx_strip();
        const fd_dev *d2 = sxb_dev(st, SXB_SEQ);
        const int pg = C.sxqpg[st] < d2->npage ? C.sxqpg[st] : 0;
        snprintf(out, (size_t)cap, "Sequencer, %s, page %d of %d", d2->page[pg].name, pg + 1, d2->npage);
        return;
    }
    if (c_sx_strip() >= 0 && !C.ov && C.sxin[c_sx_strip()] == 2 && C.sxsel[c_sx_strip()] >= 1 && C.sxsel[c_sx_strip()] <= m_sx_n(&P, c_sx_strip())) {
        const int st = c_sx_strip(), bx = C.sxsel[st] - 1;          /* in a strip's effect: said as the same effect's page on a track (231) */
        const fd_dev *d2 = m_sx_dev(&P, st, bx);
        const int pg = C.sxpg[st][bx] < d2->npage ? C.sxpg[st][bx] : 0;
        snprintf(out, (size_t)cap, "%s, %s, page %d of %d", d2->say, sx_kind_page(st, bx, pg) ? sx_kind_page(st, bx, pg) : d2->npage ? d2->page[pg].name : "", pg + 1, d2->npage);
        return;
    }
    if (c_sview() && !C.ov) {                           /* the returns and the master (34 D) */
        static const char *const SN[3] = { "Return A", "Return B", "Master" };
        const int st = C.strk, b2 = C.sxsel[st], n2 = m_sx_n(&P, st);
        if (C.sxin[st] == 2 && b2 >= 1 && b2 <= n2)
            snprintf(out, (size_t)cap, "%s, %s, page %d of %d", SN[st], m_sx_dev(&P, st, b2 - 1)->say, C.sxpg[st][b2 - 1] + 1, m_sx_dev(&P, st, b2 - 1)->npage);
        else {                                          /* (its place among the chain's devices: MACROS, SEQ, its effects, MIX, its modulators: 248) */
            int at2;
            const int of2 = c_sx_count(st, b2, &at2);
            const char *w2 = b2 == 0 ? "Mix" : b2 == SXB_SEQ ? "Sequencer" : b2 == SXB_MACS ? "Macros" : sxb_mod(st, b2) >= 0 ? sxb_dev(st, b2)->say : b2 == SXB_MODADD ? "Add a modulator" : b2 <= n2 ? m_sx_dev(&P, st, b2 - 1)->say : "Add an effect";
            if (at2) snprintf(out, (size_t)cap, "%s, %s, %d of %d", SN[st], w2, at2, of2);
            else snprintf(out, (size_t)cap, "%s, %s", SN[st], w2);
        }
        return;
    }
    if (C.ov == OV_PAGES && C.pl_mix == 2) {
        snprintf(out, (size_t)cap, "Pages. %s, %s", SP_NAME[SP_RA + C.strk], C.pl_sx == 0 ? "Mix" : sxb_dev(C.strk, C.pl_sx)->say);
        return;
    }
    if (C.ov == OV_PAGES && C.pl_mix) {
        snprintf(out, (size_t)cap, "Mixer pages. %s", SP_NAME[C.pl_dv % SP_N]);
        return;
    }
    if (C.ov == OV_PAGES) {
        snprintf(out, (size_t)cap, C.pl_pg < 0 ? "Pages. %s, front" : "Pages. %s, page %d of %d, %s", c_dev_at(C.pl_t, C.pl_dv)->say, C.pl_pg + 1, c_pl_npage(C.pl_t, C.pl_dv), c_pl_name(C.pl_t, C.pl_dv, C.pl_pg));
        return;
    }
    {
        int bar, of;
        if (c_rx_scene(&bar, &of)) {                    /* (808) */
            snprintf(out, (size_t)cap, "A scene plays once for station %d, bar %d of %d. Back or Play calls it off", (C.rx_stn & 7) + 1, bar, of);
            return;
        }
    }
    if (C.ov) {
        c_ov_item(C.ov_sel, b, sizeof b);
        snprintf(out, (size_t)cap, "%s, %s", c_ov_title(), b);
        return;
    }
    if (C.tset) {
        snprintf(out, (size_t)cap, k->type == TY_AUDIO ? "Track %d, %s, settings: where its sound goes, its input and its monitor, its level and its pan"
                 : "Track %d, %s, settings: where its sound goes, its input and its monitor, its MIDI channels out and in, the track its notes also play, its level and its pan%s", t + 1, k->name, ". Press the wheel for the track's list: its name, a copy of it, its clips wiped, the track removed");
        return;
    }
    if (C.grab && c_radio(t)) {                         /* a station of BAD RECEPTION's takes them (808) */
        snprintf(out, (size_t)cap, "Grab, the last %d bar%s. Turn the wheel for how many. Press a station's pad to put them on it, or the wheel for station %d, %s", 1 << (C.set_grab & 3), (C.set_grab & 3) ? "s" : "",
                 (C.rx_stn & 7) + 1, c_rx_station(t, C.rx_stn));
        return;
    }
    if (C.grab) {
        snprintf(out, (size_t)cap, k->type == TY_KIT ? "Grab, the last %d bar%s. Turn the wheel for how many. Press a pad to put them on it" : k->type == TY_AUDIO ? "Grab, the last %d bar%s. Turn the wheel for how many. Press the wheel to put them in clip %d"
                 : "Grab, the last %d bar%s. Turn the wheel for how many. Press the wheel to make them the sampler's sound", 1 << (C.set_grab & 3), (C.set_grab & 3) ? "s" : "", k->clip_sel + 1);
        return;
    }
    if (C.sampling) {
        const fd_rec *q = rc_get();
        if (k->type == TY_KIT && c_rec_busy())
            snprintf(out, (size_t)cap, "Sampling. Recording %s into pad %d, %s. Press a pad to end it", c_rec_say(q->src), q->slot + 1, c_pad_name(t, q->slot));
        else if (k->type == TY_KIT)
            snprintf(out, (size_t)cap, "Sampling, %s. Track %d, %s, pad %d, %s. Press a pad to record into it", c_rec_say(C.rec_src), t + 1, k->name, (k->pad_sel & (FD_NPAD - 1)) + 1, c_pad_name(t, k->pad_sel & (FD_NPAD - 1)));
        else if (c_rec_busy() && q->c < 0)
            snprintf(out, (size_t)cap, "Sampling. Recording %s onto the timeline. Press a pad to end it", c_rec_say(q->src));
        else if (c_rec_busy())
            snprintf(out, (size_t)cap, "Sampling. Recording %s into clip %d. Press a pad to end it", c_rec_say(q->src), q->c + 1);
        else
            snprintf(out, (size_t)cap, "Sampling, %s%s. Track %d, %s, clip %d. Press a pad to record into its clip", c_rec_say(C.rec_src),
                     k->ain ? ", heard through the track" : "", t + 1, k->name, k->clip_sel + 1);
        return;
    }
    if ((C.mode == MODE_SESSION || C.mixer) && (C.spg == SP_RA || C.spg == SP_RB)) {
        snprintf(out, (size_t)cap, "Return %c, %s", 'A' + C.spg - SP_RA, m_return_dev(&P, C.spg - SP_RA)->say);
        return;
    }
    if ((C.mode == MODE_SESSION || C.mixer) && C.spg == SP_MASTER) {
        const fd_res *q = rm_get();                   /* (under the lock the sound is made under: the cost is reckoned afresh if the project changed) */
        snprintf(out, (size_t)cap, "Master. The project is reckoned at %d percent of a block. This machine's limit is %d", (q->cost + 5) / 10, (q->budget > 0 ? q->budget : FD_BUDGET_MOVE) / 10);
        return;
    }
    if (c_arr()) {                                      /* the arranger (620) */
        c_arr_words(out, cap);
        return;
    }
    if (C.mode == MODE_SESSION) {
        snprintf(out, (size_t)cap, "Session, scenes %d to %d, %s, track %d, %s", C.scene_top + 1, C.scene_top + 4,
                 C.sarr && !C.mixer ? "ARRANGE" : SP_NAME[C.spg], t + 1, k->name);
        return;
    }
    if (C.mixer) { snprintf(out, (size_t)cap, "Mixer, %s", SP_NAME[C.spg]); return; }
    if (c_loop_mode()) {
        const fd_clip *c = c_clip();
        snprintf(out, (size_t)cap, "Loop, pages %d to %d, %d steps, page %d shown", c->la + 1, m_clip_end(c) + 1, c->len,
                 C.spage[t] + 1);
        return;
    }
    if (c_nb_words(out, cap))                           /* BEND (809) */
        return;
    if (c_held_steps(hs)) {
        step_text(c_clip(), hs[0], b, sizeof b);
        step_facts(c_clip(), hs[0], f, sizeof f);
        if (c_bk_step(t, hs[0]))                        /* BRACKISH: what the step does as it plays comes first (760) */
            c_bk_step_say(hs[0], 1, (float)c_bk_step(t, hs[0]), out, cap), snprintf(out + strlen(out), (size_t)cap - strlen(out), ". %s %s", b, f);
        else
            snprintf(out, (size_t)cap, "Step %d: %s %s", hs[0] % 16 + 1, b, f);
        return;
    }
    if (c_macs()) {
        snprintf(out, (size_t)cap, "Macros %d to %d of %d. Each knob is a macro, and moves every value it holds. Press the wheel to name one or to set how many there are", c_mac_page(t, 0) * 8 + 1, k->nmac < c_mac_page(t, 0) * 8 + 8 ? k->nmac : c_mac_page(t, 0) * 8 + 8, k->nmac);
        return;
    }
    if (C.trig_view) { snprintf(out, (size_t)cap, "Track %d, %s, trig page", t + 1, k->name); return; }
    if (C.pads_view && k->type == TY_KIT) {
        snprintf(out, (size_t)cap, "Track %d, pad layout, %s", t + 1, m_kit_both(k) ? "32 pads: bank 1 on the left, bank 2 on the right"
                 : m_kit_pitch(k) ? "pitches: 16 pads on the left, and the chosen pad at 16 pitches on the right"
                 : m_kit_lays(k) ? "layers: 16 pads on the left, and the chosen pad's layers on the right. The lower two rows choose a layer, and the first unlit one adds a layer. The upper two play the pad at eight pitches"
                 : "16 pads on the left, and the chosen pad at 16 strengths on the right");
        return;
    }
    if (C.pads_view) {
        if (m_t_scale(k) < 0) snprintf(out, (size_t)cap, "Track %d, scale, none: every semitone. Pad layout, %s", t + 1, layout_name(t));
        else snprintf(out, (size_t)cap, "Track %d, scale, %s %s, %s. Pad layout, %s", t + 1, FD_NOTE_NAME[m_t_root(k) % 12], FD_SCALE_NAME[m_t_scale(k)], k->ssrc == SS_TRACK ? "the track's own" : "the project's", layout_name(t));
        return;
    }
    if (!C.indev[t] && C.dev[t] == DV_SEQ && c_tumbling(t)) {
        const int n = c_clip()->tn;
        if (n) snprintf(out, (size_t)cap, "Track %d, %s. Tumble sequencer, %d note%s in it%s", t + 1, k->name, n, n == 1 ? "" : "s", c_dev_off(t, DV_SEQ) ? ", off" : "");
        else snprintf(out, (size_t)cap, "Track %d, %s. Tumble sequencer, empty. Play a pad to drop a note in", t + 1, k->name);
        return;
    }
    if (C.mapv && C.indev[t]) {
        c_map_title(b, sizeof b);
        snprintf(out, (size_t)cap, "Mapping, %s. %s. Each knob sets how far its value follows it", d->say, b + 8);
        return;
    }
    if (DV_MOD_SLOT(C.dev[t]) >= 0 && !C.indev[t]) {   /* a modulator, at the chain: which, and how much it moves */
        const int at = DV_MOD_SLOT(C.dev[t]);
        int n = 0, i;
        for (i = 0; i < k->nmap; i++)
            n += k->map[i].layer == ML_MOD && k->map[i].src == at;
        snprintf(out, (size_t)cap, "Track %d, %s. Modulator %d of %d, %s%s. %s%s", t + 1, k->name, at + 1, m_mod_n(k), d->say,
                 c_dev_off(t, C.dev[t]) ? ", off" : "", n ? "" : "It moves nothing yet. Shift and a press: MAP", "");
        if (n) {
            const size_t l = strlen(out);
            snprintf(out + l, (size_t)cap - l, "It moves %d value%s", n, n == 1 ? "" : "s");
        }
        return;
    }
    if (DV_MFX_SLOT(C.dev[t]) >= 0 && (!C.indev[t] || C.page[t][C.dev[t]] < 0)) {     /* a MIDI effect, at the chain: where it is among them */
        const int at = DV_MFX_SLOT(C.dev[t]);
        int n = 0, rank = 0, i;
        char m[160] = "";
        for (i = 0; i < FD_NMFX; i++)
            n += k->mfx[i] != MZ_NONE, rank += i <= at && k->mfx[i] != MZ_NONE;
        if (c_arp_front(t))                             /* an ARP's front: what its steps do */
            snprintf(m, sizeof m, ". Its steps. Hold one: the wheel, its kind; knob 1, its semitones");
        else if (c_mfx_front(t, MZ_CROOT))             /* devices group 5: what their fronts do */
            snprintf(m, sizeof m, ". Steps 1 to 8: DIM, MIN, MAJ, SUS, 6, minor 7, major 7, 9");
        else if (c_mfx_front(t, MZ_RAKE))
            snprintf(m, sizeof m, ". The wheel spins it, a press stops it, Shift and the wheel turn pages");
        else if (c_mfx_front(t, MZ_HSCOPE)) {          /* HARMONOSCOPE: the chord it shows, in words */
            hs_chord hc;
            uint8_t hp[8];
            int hn;
            if (c_hs_chord(t, at, &hc, hp, &hn))
                snprintf(m, sizeof m, ". %s. Knob 1 format, 2 hold, 3 history", (int)lroundf(k->mfxp[at][0]) == 3 ? hc.rwords : hc.words);
            else
                snprintf(m, sizeof m, ". No chord yet. Knob 1 format, 2 hold, 3 history");
        }
        else if (c_mfx_front(t, MZ_GRIII))
            snprintf(m, sizeof m, ". Steps: the %s. Wheel: voice, press: mute, Shift and wheel: pages", (const char *[]){ "kick", "snare", "hat", "perc" }[C.gr_voice & 3]);
        if (k->mfx[at] == MZ_MONITOR) {                 /* MONITOR: the last note played */
            uint8_t z[FD_ZMON];
            snprintf(m, sizeof m, ". No notes yet");
            if (z_monitor(t, at, z))
                for (i = 0; i < z[4]; i++)
                    if (z[32 + 12 * i + 9]) {
                        char nm[16];
                        c_note_name(t, z[32 + 12 * i + 8], 1, nm, sizeof nm);
                        snprintf(m, sizeof m, ". Last note, %s, velocity %d", nm, z[32 + 12 * i + 9]);
                        break;
                    }
        }
        snprintf(out, (size_t)cap, "Track %d, %s. MIDI effect %d of %d, %s%s%s", t + 1, k->name, rank, n, d->say, c_dev_off(t, C.dev[t]) ? ", off" : "", m);
        steps_said(out, cap, t);
        return;
    }
    if (!C.indev[t] && k->type == TY_SYNTH && C.dev[t] == DV_SOUND && c_needs(t, -1, 0))     /* its instrument is one not loaded here: said, with what it is */
        snprintf(out, (size_t)cap, "Track %d, %s, %s. %s, not loaded here: kept in the project, it plays nothing. %s plays in its place", t + 1, k->name, FD_TYPE_NAME[k->type], c_needs(t, -1, 0), d->say);
    else if (!C.indev[t])
        snprintf(out, (size_t)cap, "Track %d, %s, %s. %s%s", t + 1, k->name, FD_TYPE_NAME[k->type], d->say, c_dev_off(t, C.dev[t]) ? ", off" : "");
    else if (C.page[t][C.dev[t]] < 0 && k->type == TY_AUDIO)
        snprintf(out, (size_t)cap, "%s, clip %d's sound, %s. Press to choose one", d->say, k->clip_sel + 1, c_clip()->au ? d_sample_name(t, c_clip()->au - 1) : "none");
    else if (C.page[t][C.dev[t]] < 0 && k->type == TY_SYNTH && k->engine == EN_MULTI) {
        const mu_info *in = mu_about(t);
        if (in->state == MU_READY)
            snprintf(out, (size_t)cap, "%s, instrument, %s, %d regions. Press to choose one", d->say, in->name, in->nreg);
        else if (in->state == MU_LOADING)
            snprintf(out, (size_t)cap, "%s, loading %s, %d of %d recordings", d->say, in->name, in->done, in->nsmp);
        else
            snprintf(out, (size_t)cap, "%s, %s. Press to choose one", d->say, in->state == MU_FAILED ? "its instrument could not be read" : "no instrument");
    } else if (C.page[t][C.dev[t]] < 0 && k->type == TY_SYNTH && k->engine == EN_ZONES) {
        char a[6], c[6], r[6], zn[40];
        const float *q = k->zone[k->zsel % FD_NZONE];
        if (!k->nzone)
            snprintf(out, (size_t)cap, "%s, no zones. Press to add a sound", d->say);
        else
            snprintf(out, (size_t)cap, "%s, %d zone%s. Chosen, zone %d, %s, keys %s to %s, root %s. Press to add a sound", d->say, k->nzone, k->nzone > 1 ? "s" : "", k->zsel + 1,
                     c_zone_name(t, k->zsel, zn, sizeof zn), zone_key_name((int)q[ZF_LO], a, sizeof a), zone_key_name((int)q[ZF_HI], c, sizeof c), zone_key_name((int)q[ZF_ROOT], r, sizeof r));
    } else if (C.page[t][C.dev[t]] < 0 && k->type == TY_SYNTH && k->engine == EN_TONE) {
        tone_name(t, b, sizeof b);
        snprintf(out, (size_t)cap, "%s, sound, %s, algorithm %d. Press to choose a sound", d->say, b, tn_raw(0, k->synth[0]));
    } else if (C.page[t][C.dev[t]] < 0 && k->type == TY_SYNTH && k->engine == EN_ELASTI) {
        const fd_param *pm = &d->par[EL_MACH];
        if (el_holds(t))
            snprintf(out, (size_t)cap, "%s, sound %d of 16, %s, machine %s, warp %s. Press to choose a sound", d->say, el_place(k->synth) + 1, d_sample_name(t, el_place(k->synth)),
                     pm->choices[(int)lroundf(k->synth[EL_MACH]) & 3], el_warp_name((int)lroundf(k->synth[EL_MODE])));
        else
            snprintf(out, (size_t)cap, "%s, sound %d of 16, nothing yet. Press to choose one", d->say, el_place(k->synth) + 1);
    } else if (C.page[t][C.dev[t]] < 0 && k->type == TY_SYNTH && k->engine == EN_STRUM) {
        st_chord_say((int)lroundf(k->synth[ST_CHORD]), b, sizeof b);
        snprintf(out, (size_t)cap, "%s, chord, %s. Press to hear it string by string", d->say, b);
    } else if (C.page[t][C.dev[t]] < 0 && k->type == TY_SYNTH && k->engine == EN_EVIL)
        snprintf(out, (size_t)cap, "%s, sound, %s. Press to choose a sound", d->say, k->dname[0] ? k->dname : ev_preset_name(k->preset));
    else if (C.page[t][C.dev[t]] < 0)
        snprintf(out, (size_t)cap, "%s, sample, %s", d->say, d_sample_name(t, k->type == TY_KIT ? m_cur_slot(k) : 0));
    else if (c_brackish(t) && C.dev[t] == DV_SOUND) {  /* its page, its name, and on DICE what every note does to it (760) */
        const int pg = C.page[t][DV_SOUND], hit = (int)lroundf(k->synth[BK_ONHIT]) & 3;
        size_t i;
        snprintf(f, sizeof f, "%s", d->page[pg].name);
        for (i = 0; f[i]; i++) f[i] = (char)tolower((unsigned char)f[i]);
        snprintf(out, (size_t)cap, "%s, %s, page %d of %d. %s%s%s", d->say, f, pg + 1, d->npage, c_bk_title(t, b, sizeof b), pg == 4 ? ". On hit, " : "", pg == 4 ? (const char *[]){ "off", "nudge", "dice", "undo" }[hit] : "");
    } else if (c_radio(t) && C.dev[t] == DV_SOUND) {    /* .. and BAD RECEPTION's; on CROSS, the way of borrowing at work where that is not the one chosen (808) */
        const int pg = C.page[t][DV_SOUND];
        const char *way = pg == 1 ? c_rx_way(t, b, sizeof b) : 0;
        size_t i;
        snprintf(f, sizeof f, "%s", d->page[pg].name);
        for (i = 0; f[i]; i++) f[i] = (char)tolower((unsigned char)f[i]);
        snprintf(out, (size_t)cap, "%s, %s, page %d of %d. ", d->say, f, pg + 1, d->npage);
        if (way) snprintf(out + strlen(out), (size_t)cap - strlen(out), "%s is at work. %s", way, b);
        else snprintf(out + strlen(out), (size_t)cap - strlen(out), "%s", c_rx_title(t, b, sizeof b));
    } else if (c_pad_page(t))
        snprintf(out, (size_t)cap, "Pad %d, %s. Its level, pan, sends, way in and choke group. Page %d of %d", (k->pad_sel & (FD_NPAD - 1)) + 1,
                 c_pad_name(t, k->pad_sel), C.page[t][C.dev[t]] + 1, d->npage);
    else if (c_lay_page(t))
        snprintf(out, (size_t)cap, "Pad %d, %d layer%s. How a hit is shared among them: mode, morph, fade and no repeat. Page %d of %d", (k->pad_sel & (FD_NPAD - 1)) + 1,
                 m_lay_n(k, k->pad_sel & (FD_NPAD - 1)), m_lay_n(k, k->pad_sel & (FD_NPAD - 1)) == 1 ? "" : "s", C.page[t][C.dev[t]] + 1, d->npage);
    else
        snprintf(out, (size_t)cap, "%s, %s, page %d of %d%s", c_dev_say(t), sc_kind_name(t) ? sc_kind_name(t) : d->page[C.page[t][C.dev[t]]].name,
                 C.page[t][C.dev[t]] + 1, d->npage, C.dev[t] == DV_MIX && C.page[t][DV_MIX] == 1 ? ". Press the wheel to send it to several places"
                 : c_ev_own(t) >= 0 ? ". Its own shape on the steps: hold one and turn the wheel; with one held, knob 1 its length, knob 2 its loop" : "");     /* (docs/M0-AUDIT.md 137, 152) */
    steps_said(out, cap, t);
}
