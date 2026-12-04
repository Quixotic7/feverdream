/* The screen (docs/DESIGN.md 3.1, docs/ARCHITECTURE.md 7): drawn from scratch every frame from the focus record
 * and the model. Pictures at rest, words on touch; one thing, full screen; three sizes of type and no fourth
 * line. Every view here has its words in ui_words: nothing is shown that cannot be said. */
#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "ctl.h"
#include "multi.h"
#include "tone.h"
#include "elasti.h"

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

/* the page marks along the top: a segment a page, the current one thick; boxes for a belt's kinds */
static void marks(gfx *s, int n, int cur, int y, int front, int boxes)
{
    int i;
    if (boxes) {
        const int seg = (GW - (n - 1) * 3) / n;
        for (i = 0; i < n; i++) {
            if (i == cur) g_fill(s, i * (seg + 3), y - 1, seg, 4, 1);
            else g_rect(s, i * (seg + 3), y - 1, seg, 4, 1);
        }
        return;
    }
    {
        const int x0 = front ? 8 : 0, seg = (GW - x0 - (n - 1) * 2) / n;
        if (front) {
            if (cur < 0) g_fill(s, 0, y - 1, 4, 3, 1);
            else g_hl(s, 1, y, 2, 1);
        }
        for (i = 0; i < n; i++) {
            const int x = x0 + i * (seg + 2);
            g_hl(s, x, y, seg, 1);
            if (i == cur) {
                g_hl(s, x, y - 1, seg, 1);
                g_hl(s, x, y + 1, seg, 1);
            }
        }
    }
}

/* the 16 steps of the page shown: solid a note, dithered a chance, hollow a condition, a triangle a lock with no
 * note, a tick over a note with locks; a line under each beat; the playhead's cell inverted */
static void steps_row_at(gfx *s, int y, int ph)
{
    const int t = C.trk, page = C.spage[t];
    const fd_clip *c = c_clip();
    const int a = c->la * 16;
    int i;
    for (i = 0; i < 16; i++) {
        const int st = page * 16 + i, x = i * 8;
        const fd_trig *g = &c->t[st];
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
            if (g->chance < 100) {
                g_rect(s, x + 1, y + 2, 5, 5, 1);
                g_dith(s, x + 1, y + 2, 5, 5);
            } else if (g->cond) {
                g_rect(s, x + 1, y + 2, 5, 5, 1);
                g_set(s, x + 3, y + 4, 1);
            } else
                g_fill(s, x + 1, y + 2, 5, 5, 1);
            if (locks)
                g_hl(s, x + 2, y, 3, 1);
            if (g->flags & TF_MUTE)
                g_line(s, x, y + 7, x + 6, y + 1, 1);
        }
        if (st == ph)
            g_inv(s, x, y + 1, 7, 7);
        if (C.step[i].down && C.step[i].held && !c_loop_mode())
            g_rect(s, x - 1, y - 1, 9, 10, 1);
        if (C.cb_clip == t * FD_NC + P.t[t].clip_sel && (C.cb_mark[st / 32] >> (st % 32)) & 1u)
            g_dots(s, x, y + 8, 7, 2);
    }
}

static void steps_row(gfx *s, int y) { steps_row_at(s, y, q_step(C.trk)); }

static void corner(gfx *s)
{
    const int x = 117, y = 33;
    if (Q.rec || Q.fill || C.trig_view || C.shift_latch || (C.shift.down && C.shift.held) || (C.toggle.down && C.toggle.held)
        || C.loop_latch)
        g_fill(s, x - 2, y - 2, 13, 15, 0);             /* a notch, so it reads over the boxes */
    if (Q.rec)
        g_disc(s, x + 5, y + 5, 4, 1);
    else if (Q.fill) {
        g_rect(s, x, y, 11, 9, 1);
        g_dith(s, x, y, 11, 9);
    } else if (C.trig_view) {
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

static float picto_live(const fd_target *g, int i, float v)   /* as the sound is using it; still under the hand */
{
    return g->dv == DV_SOUND && !c_held_steps(0) && !(C.pop == POP_ENC && C.pop_enc == i)
               ? par_norm(g->p, d_live(g->track, g->p->id)) : v;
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

typedef void (*icon_fn)(gfx *, int, int);

static icon_fn fx_icon(int kind)                        /* a kind of effect's picture; a plug for one made outside the engine */
{
    static const icon_fn FX[IN_N] = { ic_plug, ic_drive, ic_crush, ic_filter, ic_comp, ic_eq, ic_trem, ic_chorus, ic_gate, ic_delay, ic_reverb, ic_lofi,
        ic_delay, ic_reverb, ic_lofi, ic_comp, ic_destroy, ic_echo, ic_bhole, ic_chorus, ic_flanger, ic_phaser, ic_djeq, ic_duck, ic_tape, ic_cass, ic_motion, ic_rings, ic_limit };
    return kind >= 0 && kind < IN_N && FX[kind] ? FX[kind] : ic_plug;
}
static icon_fn chain_icon(int t, int dv)
{
    const int slot = DV_INS_SLOT(dv);
    if (slot >= 0)
        return fx_icon(P.t[t].ins[slot]);
    switch (dv) {
    case DV_PADS: return ic_pads;
    case DV_SEQ: return c_tumbling(t) ? ic_tumble : P.t[t].seq == SQ_LANES && P.t[t].type == TY_KIT ? ic_lanes : ic_seq;
    case DV_SOUND: return P.t[t].type == TY_EMPTY ? ic_add : P.t[t].type == TY_SYNTH ? ic_synth : P.t[t].type == TY_KIT ? ic_kit : ic_sampler;
    case DV_ADD: return ic_add;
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

static void level_meter(gfx *s, int t, float v)        /* a track's meter, live, with the level's mark across it */
{
    const int x = 116, y = 2, h = 44, lv = (int)(sqrtf(d_meter(t) > 1 ? 1 : d_meter(t)) * (float)(h - 2));
    g_rect(s, x, y, 10, h, 1);
    g_fill(s, x + 2, y + h - 1 - lv, 6, lv, 1);
    g_fill(s, x - 3, y + h - 2 - (int)(v * (float)(h - 3)), 16, 2, 1);
    g_hl(s, x - 2, y + h - 2 - (int)(v * (float)(h - 3)) + 2, 14, 0);
}

static int dv_focus(gfx *s);                            /* a knob touched or turned: the device page's own card (below) */
static int draw_enc(gfx *s) { return dv_focus(s); }

/* the page turned while a knob is touched: its marks, its name and its place, for 0.6 s; then the card again */
static void page_flash(gfx *s)
{
    const int t = C.trk;
    const fd_dev *d = c_dev(t);
    const int pg = C.page[t][C.dev[t]];
    int i;
    marks(s, d->npage, pg, 1, d->front, 0);
    page_name(s, page_title(t, d, pg), 20);
    for (i = 0; i < d->npage && i < 9; i++) {
        if (i == pg) g_fill(s, 1 + i * 14, 42, 10, 10, 1);
        else g_rect(s, 1 + i * 14, 42, 10, 10, 1);
    }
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
    char nm[8];
    notes[0] = 0;
    for (i = 0; i < n && k < ncap - 6; i++) {
        if (P.t[C.trk].type == TY_KIT) snprintf(nm, sizeof nm, "%.7s", c_pad_name(C.trk, c->n[idx[i]].pitch - 36));     /* (a kit's step by its pad's own name, as the screen has it) */
        else m_note_name(c->n[idx[i]].pitch, nm);
        k += snprintf(notes + k, (size_t)(ncap - k), "%s%s", i ? " " : "", nm);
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
static void draw_held(gfx *s, int st)
{
    const int t = C.trk, kit = P.t[t].type == TY_KIT;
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
    for (i = 0, w = 0; i < n; i++) {
        if (kit) snprintf(nm[i], sizeof nm[i], "%.7s", c_pad_name(t, pit[i] - 36));
        else m_note_name(pit[i], nm[i]);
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
    snprintf(b, sizeof b, "%d", vel);
    g_text(s, GW - g_textw(b, 2), 1, b, 1, 2);
    g_rect(s, 90, 18, 38, 4, 1);
    g_fill(s, 90, 18, vel * 38 / 127, 4, 1);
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

static void draw_loop(gfx *s)                           /* the clip's pages as boxes and its length large */
{
    const fd_clip *c = c_clip();
    const int e = m_clip_end(c), shown = C.spage[C.trk], pp = q_page(C.trk);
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
    {
        const int full = c->len / 16, rest = c->len % 16;
        if (!full) snprintf(b, sizeof b, "%d STEP%s", rest, rest > 1 ? "S" : "");
        else if (rest) snprintf(b, sizeof b, "%d PAGE%s + %d", full, full > 1 ? "S" : "", rest);
        else snprintf(b, sizeof b, "%d PAGE%s", full, full > 1 ? "S" : "");
    }
    if (c_laning(C.trk)) {                              /* under LANES the pads set the chosen pad's lane, or every lane: its length, speed and direction */
        const int ln = P.t[C.trk].pad_sel & (FD_NLANE - 1), n = m_lane_len(c, ln);
        char w[28];
        snprintf(b, sizeof b, "%d STEP%s", n, n > 1 ? "S" : "");
        g_fit(s, 2, 24, 124, b, 1, 2);
        snprintf(w, sizeof w, "%.6s %s %s%s", C.lane_all ? "ALL" : c_pad_name(C.trk, ln), FD_SPEED_NAME[m_lane_speed(c, ln)], FD_DIR_NAME[m_lane_dir(c, ln) % DIR_N], c->feel ? " TRIP" : "");
        SM(s, 2, 43, w);
    } else {
        char w[28];
        g_fit(s, 2, 24, 124, b, 1, 2);
        snprintf(w, sizeof w, "%s %s%s", FD_SPEED_NAME[c->speed & 7], FD_DIR_NAME[c->dir % DIR_N], c->feel ? " TRIPLET" : "");
        SM(s, 2, 43, w);
    }
    /* The shown page's 16 steps as the note view draws them, with the playhead (the owner, docs/M0-AUDIT.md 95): the
     * direction is set here, so which way it runs is seen here. A dot is a step inside the loop, so where the loop
     * ends is still read from this row. Under LANES the playhead is the chosen pad's lane's own */
    steps_row_at(s, 54, c_laning(C.trk) ? q_lane_step(C.trk, P.t[C.trk].pad_sel & (FD_NPAD - 1)) : q_step(C.trk));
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
        if (c_ov_split(k, b, sizeof b, val, sizeof val)) {     /* a setting: its name small at the left, its value large at the right, both whole */
            g_text(s, x, y + 4, b, 1, 1);
            g_text(s, GW - 1 - g_textw(val, 2), y, val, 1, 2);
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
                snprintf(up, sizeof up, "%s", TOOL_NAME[k % TOOL_N]);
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
         * what is done at once a diamond, a choice changed where it stands a switch, a sound its own wave */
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
    g_tiny(s, 2, 1, C.nm_for == PROJ_RENAME ? "RENAME" : "SAVE AS", 0, 1);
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
 * one doubled, blinking; a stopping one blinking; a clip outlined; an empty slot a dot. */
static void draw_clips(gfx *s)
{
    const int bl = (C.now / 250u) & 1u;
    int c, r;
    for (c = 0; c < FD_NT; c++) {
        const int x = c * 16 + 1;
        if (c == C.trk) g_fill(s, x, 0, 14, 2, 1);
        else if (P.t[c].mute) g_dots(s, x, 1, 14, 2);
    }
    for (r = 0; r < 4; r++)
        for (c = 0; c < FD_NT; c++) {
            const int sc = C.scene_top + r, x = c * 16 + 1, y = 4 + r * 15;
            const int playing = Q.playing && Q.tr[c].clip == sc && c_clip_has(c, sc), queued = Q.tr[c].queued == sc;
            const int stopping = playing && Q.tr[c].queued == -2;
            if (sc >= FD_NC)
                continue;
            if (playing && !(stopping && bl)) {
                int k;
                g_fill(s, x, y, 14, 13, 1);
                for (k = 0; k < 4; k++)                 /* the play mark, black */
                    g_vl(s, x + 5 + k, y + 3 + k, 7 - 2 * k, 0);
            } else if (queued && !bl) {
                g_rect(s, x, y, 14, 13, 1);
                g_rect(s, x + 2, y + 2, 10, 9, 1);
            } else if (c_clip_has(c, sc) || queued || playing)
                g_rect(s, x, y, 14, 13, 1);
            else
                g_fill(s, x + 6, y + 5, 2, 2, 1);
        }
}

static int g_track_par = MX_LEVEL;                      /* TRACK: the value its bars show, the last knob touched */

static void icons8(gfx *s, int y0, int rh);
static void page_name(gfx *s, const char *text, int y);

/* a return's page, or the master's: its values as their pictures, a knob each, and its name in the line. The master's
 * also shows what the project costs (docs/M0-AUDIT.md 32): a bar a whole block wide, filled as far as the project is
 * reckoned at, a post where this machine's budget stands, and a mark above for the 99th block of a hundred as timed */
static void draw_bus(gfx *s)
{
    char name[20];
    const fd_dev *d;
    if (C.spg == SP_MASTER) {
        const fd_res *q = rm_get();                   /* (under the lock the sound is made under: the cost is reckoned afresh if the project changed) */
        const int cost = q->cost > 1000 ? 1000 : q->cost, lim = q->budget > 0 ? q->budget : FD_BUDGET_MOVE, p99 = (int)(q->p99 * 1000.0f);
        icons8(s, 1, 15);
        g_rect(s, 1, 24, 126, 9, 1);
        g_fill(s, 3, 26, cost * 122 / 1000, 5, 1);
        g_vl(s, 2 + lim * 122 / 1000, 21, 15, 1);
        if (p99 > 0)
            g_fill(s, 2 + (p99 > 1000 ? 1000 : p99) * 122 / 1000, 36, 2, 4, 1);
        page_name(s, "MASTER", 48);
        return;
    }
    icons8(s, 1, 19);
    d = m_return_dev(&P, C.spg - SP_RA);
    if (P.ret_ins[C.spg - SP_RA] && d->npage > 1)       /* an effect of the chains' with more pages than one: a block a page along the top, Shift and the wheel to move */
        marks(s, d->npage, c_ret_page(C.spg - SP_RA), 41, 0, 1);                /* (a name too long for the slot beside its letter gives up the space, and is then cut as every name is) */
    snprintf(name, sizeof name, strlen(d->name) > 7 ? "%c:%s" : "%c: %s", 'A' + C.spg - SP_RA, d->name);
    page_name(s, name, 48);
}

static void draw_session(gfx *s)
{
    int t, i;
    if (C.spg == SP_CLIP) {
        draw_clips(s);
        return;
    }
    if (C.spg >= SP_RA) {
        draw_bus(s);
        return;
    }


    /* A page of the mixer says which it is (docs/M0-AUDIT.md 98): LEVEL, PAN and the sends looked alike at rest. A lit
     * bar along the top with its name and a block a page, as a device's page has; a number under every track, the
     * chosen one's lit; and PAN a row of dials, not of bars */
    {
        char b[24];
        if (C.spg == SP_TRACK) snprintf(b, sizeof b, "MIXER: TRACK %d", C.trk + 1);
        else snprintf(b, sizeof b, "MIXER: %s", SP_NAME[C.spg]);
        g_fill(s, 0, 0, GW, 8, 1);
        g_tiny(s, 2, 1, b, 0, 1);
        for (i = 0; i < SP_N; i++) {
            const int bx = 127 - (SP_N - i) * 6;
            if (i == C.spg) g_fill(s, bx, 2, 4, 4, 0);
            else g_rect(s, bx, 2, 4, 4, 0);
        }
    }
    for (t = 0; t < FD_NT; t++) {
        const int x = t * 16 + 3, h = 40, lv = (int)(sqrtf(d_meter(t) > 1 ? 1 : d_meter(t)) * (float)h);
        const float v = dev_get(t, DV_MIX, C.spg == SP_TRACK ? g_track_par : MX_LEVEL + C.spg - SP_LEVEL);
        char n[2] = { (char)('1' + t), 0 };
        if (C.spg == SP_PAN) {                          /* a dial: its mark at the top is the middle */
            const float a = (v - 0.5f) * 2.4f;
            g_circ(s, x + 4, 30, 6, 1);
            g_vl(s, x + 4, 20, 3, 1);
            g_line(s, x + 4, 30, x + 4 + (int)lroundf(sinf(a) * 6.0f), 30 - (int)lroundf(cosf(a) * 6.0f), 1);
            g_fill(s, x + 3, 44 - lv * 8 / h, 3, lv * 8 / h, 1);     /* and what the track is sounding, small under it */
        } else {
            g_rect(s, x, 11, 9, h + 2, 1);
            g_fill(s, x + 2, 12 + h - lv, 5, lv, 1);
            g_hl(s, x - 1, 12 + h - (int)(v * (float)h), 11, 1);       /* the value's mark */
        }
        if (t == C.trk)
            g_fill(s, x - 1, 55, 11, 8, 1);
        g_tiny(s, x + 3, 57, n, t != C.trk, 1);
        if (P.t[t].mute)
            g_line(s, x, 11, x + 8, h + 12, 1);
        if (Q.tr[t].clip >= 0 && Q.playing)
            g_fill(s, x + 11, 48, 2, 4, 1);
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
enum { BL_NONE, BL_OSC, BL_FILTER, BL_FENV, BL_AENV, BL_LFO, BL_MIX, BL_SAMPLE };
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
    if (g->dv != DV_SOUND || c_held_steps(0) || (C.pop == POP_ENC && c_target(C.pop_enc, &hand) && hand.p == q))
        return par_norm(q, dv_raw(g, picto, 0));
    return par_norm(q, d_live(g->track, q->id));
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
    int i, prev = mid, fy;
    for (i = 0; i < w; i += 4)
        g_set(s, x + i, mid, 1);
    for (i = 0; i < w; i++) {
        const float t = (float)i / (float)w * 2.0f + ph * 0.025f;
        float nz = sinf((float)i * 12.9898f + ph * 3.1f) * 43758.5453f, v;
        int py, lo, hi, span;
        nz = (nz - (float)(int)nz) * noise * 0.65f;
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
    default: break;
    }
}
/* The page's picture, from y 9 to 40: the pictures two or more of its knobs belong to, the first two of them as the
 * knobs lie; one alone has the width. 0: the page has none, and its pictograms are drawn instead */
static int dv_hero(gfx *s)
{
    fd_target g, base;
    int bl[2] = { 0, 0 }, cnt[8] = { 0 }, use[8] = { 0 }, n = 0, i, have = 0, level = 0;
    for (i = 0; i < 8; i++)
        if (c_target(i, &g) && !g.trig) {
            const int b = dv_block(g.d, g.p->picto);
            if (!have)
                base = g, have = 1;
            cnt[b]++;
            use[b] += !c_idle(&g, 0);                   /* a picture all of whose knobs do nothing as things stand is drawn greyed */
            level |= g.p->picto == PIC_LEVEL;
        }
    for (i = 0; i < 8 && n < 2; i++)
        if (c_target(i, &g) && !g.trig) {
            const int b = dv_block(g.d, g.p->picto);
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
/* the header: the device, the page, and a block a page at the right, the shown one solid; a dotted line under it.
 * A device with a front item (a sampler's sample) has a block for that first, marked with a dot */
static void dv_header(gfx *s, const fd_dev *d, const char *page, int cur)
{
    const int n = d->npage + (d->front ? 1 : 0), x0 = 128 - n * 7;
    char tag[16], pn[12];
    int i, x, room;
    snprintf(tag, sizeof tag, "%.13s", d->name);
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
    room = (x0 - 4 - g_tinyw(tag, 1) - 5) / 4;
    snprintf(pn, sizeof pn, "%.*s", room < 0 ? 0 : room > 10 ? 10 : room, page);
    x = g_tiny(s, 1, 1, tag, 1, 1);
    if (pn[0]) {
        g_set(s, x, 2, 1), g_set(s, x, 4, 1);
        g_tiny(s, x + 3, 1, pn, 1, 1);
    }
    for (i = 0; i < n; i++) {
        const int bx = x0 + i * 7, pg = i - (d->front ? 1 : 0);
        if (pg == cur) g_fill(s, bx, 1, 5, 5, 1);
        else g_rect(s, bx, 1, 5, 5, 1);
        if (pg < 0)
            g_set(s, bx + 2, 3, pg != cur);
    }
    g_inv(s, 0, 0, GW, 7);                              /* inside the device: its header lit, dark words on it, so that being in is seen at once
                                                           (the owner, docs/M0-AUDIT.md 91). At the chain it is words on the dark, over a dotted line */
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
 * side read as one word (NOTES TOMIDI OUT), and a ninth letter was cut (CONDITIO). So a name is brought to seven: its
 * space goes first, then its vowels from the right, never a word's first letter */
static void lab_fit(char out[9], const char *l)
{
    static const char *const SHORT[][2] = { { "NOTES TO", "ALSO TO" }, { "CONDITION", "COND" }, { "FUNCTION", "FUNC" } };
    char b[16];
    int n, i;
    snprintf(b, sizeof b, "%s", l);
    for (i = 0; i < 3; i++)                             /* (a name whose seven letters would be no word: its own short one) */
        if (!strcmp(l, SHORT[i][0]))
            snprintf(b, sizeof b, "%s", SHORT[i][1]);
    n = (int)strlen(b);
    while (n > 7) {
        char *sp = strchr(b, ' ');
        if (sp) { memmove(sp, sp + 1, strlen(sp)); n--; continue; }
        for (i = n - 1; i > 0; i--)
            if (strchr("AEIOU", b[i]))
                break;
        if (i <= 0) { b[7] = 0; break; }
        memmove(b + i, b + i + 1, strlen(b + i)), n--;
    }
    snprintf(out, 9, "%s", b);
}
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
        lab_fit(lab, g.p->label);
        g_tiny(s, cx + (32 - g_tinyw(lab, 1)) / 2, y, lab, 1, 1);
        env_said(&g);
        fd_icon(s, g.p->picto == PIC_MIXLEVEL ? PIC_LEVEL : g.p->picto, cx + 4, y + 8, 24, 12, picto_live(&g, i, v), raw, ph, g.track);
        fd_icon_env(-1, 0);
        if (c_idle(&g, 0))
            dv_grey(s, cx + 1, y, 30, 21);
    }
}
static void title_bar(gfx *s, const char *t)            /* a page's name on a lit bar along the top, in the small face */
{
    g_fill(s, 0, 0, GW, 8, 1);
    g_tiny(s, 2, 1, t, 0, 1);
}
static void dv_icons(gfx *s) { icons_named(s, 11, 27); }
static void steps_row(gfx *s, int y);
/* The page whole. steps: the sequencer's page has the steps along the bottom where another device has its knobs */
static void dv_page(gfx *s, int t, const fd_dev *d, int steps)
{
    const fd_page *pg = c_page(0);
    const int idx = pg ? (int)(pg - d->page) : 0;
    dv_header(s, d, !C.indev[t] && !C.trig_view ? 0 : pg && idx >= 0 && idx < d->npage ? page_title(t, d, idx) : "", idx);
    if (steps) {
        icons_named(s, 9, 21);
        steps_row(s, 53);
    } else if (dv_hero(s))
        dv_strip(s);
    else
        dv_icons(s);
}
/* a value in the small face at twice its size, ending at `right` if right > 0, else beginning at x: whole if it fits
 * `room` dots, else its number large with its unit under it, else small */
static void dv_value(gfx *s, int x, int right, int y, int room, const char *num, const char *unit)
{
    char b[28];
    snprintf(b, sizeof b, "%s%s", num, unit);
    if (g_tinyw(b, 2) <= room)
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
 * with no such picture, its own pictogram large (an arc where it has none); and the eight knobs as marks, its own solid */
static int dv_focus(gfx *s)
{
    fd_target g;
    char num[16], unit[8], sp[64], kt[4];
    const char *idle;
    float raw, v;
    int i, b;
    if (!c_target(C.pop_enc, &g))
        return 0;
    raw = c_target_get(&g), v = dv_clamp(par_norm(g.p, raw), 0, 1);
    par_text(g.p, raw, num, unit, sp);
    c_tone_pair(&g, num, sp);
    g_fill(s, 0, 0, GW, 9, 1);
    i = g_tiny(s, 3, 2, g.p->label, 0, 1);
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
    b = g.trig ? BL_NONE : dv_block(g.d, g.p->picto);
    if (b) {
        sc_block(s, b, 2, 12, b == BL_OSC || b == BL_LFO ? 72 : 74, 39, &g, g.p->picto);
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
    for (i = 0; i < 8; i++) {
        const int dx = 12 + i * 13 + (i >= 4 ? 4 : 0);
        if (i == (C.pop_enc & 7)) g_fill(s, dx, 57, 8, 4, 1);
        else g_hl(s, dx + 1, 59, 6, 1);
    }
    return 1;
}

/* MULTI's front item (docs/M0-AUDIT.md 101): the keys, a column a key from the lowest note to the highest. A key that
 * plays a recording has a short bar; one sounding now, a tall one, three columns wide so that it is seen. The C's are
 * marked under them. While an instrument is read, a bar fills as its recordings come in. Under it, its name */
static void draw_multi(gfx *s)
{
    const int t = C.trk;
    const mu_info *in = mu_about(t);
    const fd_dev *d = c_dev(t);
    uint8_t keys[16];
    char nm[16];
    int k;
    marks(s, d->npage, -1, 1, 1, 0);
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
    const fd_dev *d = c_dev(t);
    const int mach = (int)lroundf(k->synth[EL_MACH]);
    float v[EL_VIEW];
    int i, a, b;
    marks(s, d->npage, -1, 1, 1, 0);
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
        for (i = 1; i < n && n > 0; i++)
            g_vl(s, a + (b - a) * i / n, 41, 3, 1);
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
    const fd_dev *d = c_dev(t);
    uint8_t mod[4];
    char nm[16];
    int fb = -1, ox = 0, oy = 0, i, m, lane = 0;
    tn_algo(algo, mod, &fb, &ox, &oy);
    marks(s, d->npage, -1, 1, 1, 0);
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
    const fd_dev *d = c_dev(t);
    int i;
    marks(s, d->npage, -1, 1, 1, 0);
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
    const float lv = C.rec_src == RS_MIX ? d_meter(FD_NT) : rc_in_peak(), v = lv > 1 ? 1 : lv < 0 ? 0 : lv;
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
/* The mapping view (docs/M0-AUDIT.md 99): the source on the bar, and under each knob's name how far its value follows
 * it, a bar from the middle to the right or to the left. A value that cannot follow anything is greyed */
/* A kit's macros (docs/M0-AUDIT.md 100): eight tanks in a row, one under each knob, each filled as far as its macro
 * stands. One that holds values is filled solid; one that holds none yet is filled with a dither, so that it is seen
 * which macros do something. A knob with no macro has a low dotted mark. No words: a knob touched has the screen
 * for its name and value. The second eight are the same row again, with two bars at the right of the title */
static void draw_macros(gfx *s)
{
    const fd_track *t = &P.t[C.trk];
    int i, j;
    title_bar(s, C.mac_bank ? "MACROS 9-16" : "KIT MACROS");
    for (i = 0; i < 8; i++) {
        const int m = C.mac_bank * 8 + i, x = 2 + i * 16, top = 13, h = 49;
        int holds = 0, fill, y;
        if (m >= t->nmac) {
            for (j = 0; j < 12; j += 2)
                g_set(s, x + j, top + h - 1, 1);
            continue;
        }
        for (j = 0; j < t->nmap; j++)
            holds |= t->map[j].layer == ML_MAC && t->map[j].src == m;
        g_rect(s, x, top, 12, h, 1);
        fill = (int)(t->mac[m] * (float)(h - 4) + 0.5f);
        for (y = top + h - 2 - fill; y < top + h - 2; y++)
            for (j = 2; j < 10; j++)
                if (holds || ((j + y) & 1))
                    g_set(s, x + j, y, 1);
        g_hl(s, x + 1, top + h - 3 - fill, 10, 1);       /* where it stands, seen at nothing too */
        if (m == C.map_src[ML_MAC] % FD_NMAC)            /* the one turned last, which a name and a mapping are for */
            g_fill(s, x + 3, top - 2, 6, 1, 1);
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
        lab_fit(lab, g.p->label);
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
    const float lv = C.rec_src == RS_MIX ? d_meter(FD_NT) : rc_in_peak();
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
        snprintf(b, sizeof b, "%s", REC_NAME[C.rec_src % RS_N]);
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
    return P.t[t].type == TY_KIT ? (m_kit_both(&P.t[t]) ? "32 PADS" : m_kit_lays(&P.t[t]) ? "LAYERS" : m_kit_pitch(&P.t[t]) ? "PITCHES" : "VELOCITY") : FD_LAYOUT_NAME[P.t[t].layout % LY_N];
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
    if (held_step() >= 0 && (C.trig_view || !C.indev[t])) {   /* a step held: the screen is the step */
        draw_held(s, C.spage[t] * 16 + held_step());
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
    } else if (!C.indev[t] && (C.dev[t] == DV_ADD || (C.dev[t] == DV_SOUND && P.t[t].type == TY_EMPTY))) {     /* the +: nothing here yet to turn. A press lists the effects */
        big(s, ic_add, 46, 8);
    } else if (C.dev[t] == DV_SEQ && c_tumbling(t)) {   /* TUMBLE under the wheel: the polygon has the screen; inside it, with its page's name */
        if (C.indev[t]) {
            marks(s, d->npage, C.page[t][DV_SEQ], 1, d->front, 0);
            draw_tumbler(s, 64, 26, 20);
            page_name(s, d->page[0].name, IN_Y);
        } else
            draw_tumbler(s, 64, 31, 29);
        corner(s);
        return;
    } else if (C.indev[t] && C.page[t][C.dev[t]] < 0) {
        if (P.t[t].type == TY_SYNTH && P.t[t].engine == EN_MULTI)
            draw_multi(s);
        else if (P.t[t].type == TY_SYNTH && P.t[t].engine == EN_TONE)
            draw_tone(s);
        else if (P.t[t].type == TY_SYNTH && P.t[t].engine == EN_ELASTI)
            draw_elasti(s);
        else
            draw_front(s);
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

void ui_draw(gfx *s, uint32_t now)
{
    int i;
    const int rest = note_rest();
    (void)now;
    if ((C.mode == MODE_SESSION || C.mixer) && C.spg == SP_TRACK && C.pop == POP_ENC && C.pop_enc < MX_NP)
        g_track_par = C.pop_enc;                        /* TRACK: the bars follow the knob touched */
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
        if (C.ov == OV_LAYOUT) draw_layout(s);
        else if (C.ov == OV_NAME) draw_name(s);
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
    if (C.macv && C.mode == MODE_NOTE) {                /* a kit's macros on the knobs (docs/M0-AUDIT.md 99) */
        if (C.pop == POP_ENC && draw_enc(s))
            return;
        draw_macros(s);
        return;
    }
    if (C.now < C.tpop_until) {                         /* a track chosen: the popup, for a second */
        track_pop(s, C.tpop_trk);
        return;
    }
    if (C.pop == POP_ENC && C.now < C.pflash_until && C.mode == MODE_NOTE && C.indev[C.trk]) {
        page_flash(s);                                  /* the wheel turned under a touched knob: the page, briefly */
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
    if (C.copy.down) { draw_mod(s, 0); return; }        /* no click of their own: their mark comes at the press */
    if (C.del.down) { draw_mod(s, 1); return; }
    if (C.mute.down && C.mute.held) { draw_mod(s, 2); return; }
    /* Shift held draws nothing of its own: the step icons are printed and lit on the surface. The corner says it. */
    for (i = 0; i < 4 && C.mode == MODE_NOTE; i++)
        if (C.trkb[i].down && C.trkb[i].held) {         /* a track button held: the track popup */
            track_pop(s, C.bank * 4 + i);
            return;
        }
    if (C.mode == MODE_SESSION || C.mixer) {
        if (C.now < C.sbelt_until) {
            static const icon_fn RET[3] = { ic_delay, ic_reverb, ic_chorus };       /* a return's box is the effect it holds */
            icon_fn ic[SP_N] = { ic_clip, ic_track, ic_level, ic_pan, ic_send1, ic_send2, 0, 0, ic_master };
            ic[SP_RA] = P.ret_ins[0] ? fx_icon(P.ret_ins[0]) : RET[P.ret[0] % 3], ic[SP_RB] = P.ret_ins[1] ? fx_icon(P.ret_ins[1]) : RET[P.ret[1] % 3];
            belt(s, ic, SP_N, C.spg, C.sbelt_off, SP_NAME[C.spg], 0);
        } else {
            draw_session(s);
            corner(s);
        }
        return;
    }
    if (C.mapv && C.indev[C.trk] && !c_held_steps(0)) {
        draw_map(s);
        return;
    }
    draw_note(s);
}

/* ------------------------------------------------------------------ the page in words */
void ui_words(char *out, int cap)
{
    const int t = C.trk;
    const fd_track *k = &P.t[t];
    const fd_dev *d = c_dev(t);
    char b[48], f[48];
    int hs[16];
    if (C.ov == OV_TEMPO) { snprintf(out, (size_t)cap, "Tempo: %.1f", (double)P.bpm); return; }
    if (C.ov) {
        c_ov_item(C.ov_sel, b, sizeof b);
        snprintf(out, (size_t)cap, "%s, %s", c_ov_title(), b);
        return;
    }
    if (C.tset) {
        snprintf(out, (size_t)cap, k->type == TY_AUDIO ? "Track %d, %s, settings: where its sound goes, whether it hears the input, its level and its pan"
                 : "Track %d, %s, settings: where its sound goes, whether it hears the input, its MIDI channels out and in, the track its notes also play, its level and its pan%s", t + 1, k->name, ". Press the wheel for the track's list: its name, a copy of it, its clips wiped, the track removed");
        return;
    }
    if (C.grab) {
        snprintf(out, (size_t)cap, k->type == TY_KIT ? "Grab, the last %d bar%s. Turn the wheel for how many. Press a pad to put them on it" : k->type == TY_AUDIO ? "Grab, the last %d bar%s. Turn the wheel for how many. Press the wheel to put them in clip %d"
                 : "Grab, the last %d bar%s. Turn the wheel for how many. Press the wheel to make them the sampler's sound", 1 << (C.set_grab & 3), (C.set_grab & 3) ? "s" : "", k->clip_sel + 1);
        return;
    }
    if (C.macv && C.mode == MODE_NOTE) {
        snprintf(out, (size_t)cap, "Kit macros %d to %d of %d. Each knob is a macro, and moves every value it holds. Press the wheel to name one or to set how many there are", C.mac_bank * 8 + 1, k->nmac < C.mac_bank * 8 + 8 ? k->nmac : C.mac_bank * 8 + 8, k->nmac);
        return;
    }
    if (C.sampling) {
        static const char *const FROM[RS_N] = { "the input", "the input's left side", "the input's right side", "the mix" };
        const fd_rec *q = rc_get();
        if (k->type == TY_KIT && c_rec_busy())
            snprintf(out, (size_t)cap, "Sampling. Recording %s into pad %d, %s. Press a pad to end it", FROM[q->src % RS_N], q->slot + 1, c_pad_name(t, q->slot));
        else if (k->type == TY_KIT)
            snprintf(out, (size_t)cap, "Sampling, %s. Track %d, %s, pad %d, %s. Press a pad to record into it", FROM[C.rec_src % RS_N], t + 1, k->name, (k->pad_sel & (FD_NPAD - 1)) + 1, c_pad_name(t, k->pad_sel & (FD_NPAD - 1)));
        else if (c_rec_busy())
            snprintf(out, (size_t)cap, "Sampling. Recording %s into clip %d. Press a pad to end it", FROM[q->src % RS_N], q->c + 1);
        else
            snprintf(out, (size_t)cap, "Sampling, %s%s. Track %d, %s, clip %d. Press a pad to record into its clip", FROM[C.rec_src % RS_N],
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
    if (C.mode == MODE_SESSION) {
        snprintf(out, (size_t)cap, "Session, scenes %d to %d, %s, track %d, %s", C.scene_top + 1, C.scene_top + 4,
                 SP_NAME[C.spg], t + 1, k->name);
        return;
    }
    if (C.mixer) { snprintf(out, (size_t)cap, "Mixer, %s", SP_NAME[C.spg]); return; }
    if (c_loop_mode()) {
        const fd_clip *c = c_clip();
        snprintf(out, (size_t)cap, "Loop, pages %d to %d, %d steps, page %d shown", c->la + 1, m_clip_end(c) + 1, c->len,
                 C.spage[t] + 1);
        return;
    }
    if (c_held_steps(hs)) {
        step_text(c_clip(), hs[0], b, sizeof b);
        step_facts(c_clip(), hs[0], f, sizeof f);
        snprintf(out, (size_t)cap, "Step %d: %s %s", hs[0] % 16 + 1, b, f);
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
    if (!C.indev[t])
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
    } else if (C.page[t][C.dev[t]] < 0)
        snprintf(out, (size_t)cap, "%s, sample, %s", d->say, d_sample_name(t, k->type == TY_KIT ? m_cur_slot(k) : 0));
    else if (c_pad_page(t))
        snprintf(out, (size_t)cap, "Pad %d, %s. Its level, pan, sends, way in and choke group. Page %d of %d", (k->pad_sel & (FD_NPAD - 1)) + 1,
                 c_pad_name(t, k->pad_sel), C.page[t][C.dev[t]] + 1, d->npage);
    else if (c_lay_page(t))
        snprintf(out, (size_t)cap, "Pad %d, %d layer%s. How a hit is shared among them: mode, morph, fade and no repeat. Page %d of %d", (k->pad_sel & (FD_NPAD - 1)) + 1,
                 m_lay_n(k, k->pad_sel & (FD_NPAD - 1)), m_lay_n(k, k->pad_sel & (FD_NPAD - 1)) == 1 ? "" : "s", C.page[t][C.dev[t]] + 1, d->npage);
    else
        snprintf(out, (size_t)cap, "%s, %s, page %d of %d", d->say, d->page[C.page[t][C.dev[t]]].name,
                 C.page[t][C.dev[t]] + 1, d->npage);
}
