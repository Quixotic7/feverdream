/* The screen (docs/DESIGN.md 3.1, docs/ARCHITECTURE.md 7): drawn from scratch every frame from the focus record
 * and the model. Pictures at rest, words on touch; one thing, full screen; three sizes of type and no fourth
 * line. Every view here has its words in ui_words: nothing is shown that cannot be said. */
#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "ctl.h"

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

/* The step card, while a step is held (Screen system 2): S and the step's number in a box of 3 characters, and in
 * a slot of 7 beside it the step's notes or chord, or the velocity or length while those are set. 2x; a longer text
 * is cut, never shrunk. */
static void step_card(gfx *s, int y)
{
    const int st = held_step();
    char box[8], line[40];
    if (st < 0)
        return;
    snprintf(box, sizeof box, "S%d", st + 1);
    g_fill(s, 0, y - 1, 38, 16, 1);
    g_text(s, (38 - g_textw(box, 2)) / 2, y, box, 0, 2);
    if (C.pop == POP_TEXT)
        snprintf(line, sizeof line, "%.3s %s", C.pop_label, C.pop_num);
    else
        step_text(c_clip(), C.spage[C.trk] * 16 + st, line, sizeof line);
    line[7] = 0;
    g_text(s, 41, y, line, 1, 2);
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
static void steps_row(gfx *s, int y)
{
    const int t = C.trk, page = C.spage[t];
    const fd_clip *c = c_clip();
    const int a = c->la * 16, ph = q_step(t);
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
    b[4] = n > 9 ? '1' : (char)('0' + n), b[5] = n > 9 ? (char)('0' + n - 10) : 0, b[6] = 0;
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
static void ic_euclid(gfx *s, int x, int y)             /* hits spread evenly round a circle */
{
    g_circ(s, x + 9, y + 9, 7, 1);
    g_fill(s, x + 8, y + 1, 3, 3, 1), g_fill(s, x + 14, y + 6, 3, 3, 1), g_fill(s, x + 12, y + 13, 3, 3, 1), g_fill(s, x + 4, y + 13, 3, 3, 1), g_fill(s, x + 1, y + 6, 3, 3, 1);
}
static void ic_rotate(gfx *s, int x, int y)             /* round, and in again at the other end */
{
    const int p[] = { x + 14, y + 5, x + 9, y + 2, x + 4, y + 5, x + 2, y + 10, x + 5, y + 15, x + 11, y + 16, x + 15, y + 12 };
    poly(s, p, 7);
    g_line(s, x + 15, y + 12, x + 11, y + 11, 1), g_line(s, x + 15, y + 12, x + 16, y + 8, 1);
}
static void ic_shift(gfx *s, int x, int y)              /* steps, and the way they are pushed */
{
    g_fill(s, x + 1, y + 11, 4, 5, 1), g_fill(s, x + 7, y + 11, 4, 5, 1), g_rect(s, x + 13, y + 11, 4, 5, 1);
    g_hl(s, x + 2, y + 5, 13, 1), g_line(s, x + 11, y + 2, x + 15, y + 5, 1), g_line(s, x + 11, y + 8, x + 15, y + 5, 1);
}
static void ic_reverse(gfx *s, int x, int y)            /* played from the other end */
{
    g_fill(s, x + 1, y + 11, 4, 5, 1), g_rect(s, x + 7, y + 11, 4, 5, 1), g_fill(s, x + 13, y + 11, 4, 5, 1);
    g_hl(s, x + 2, y + 5, 13, 1), g_line(s, x + 6, y + 2, x + 2, y + 5, 1), g_line(s, x + 6, y + 8, x + 2, y + 5, 1);
}
static void ic_invert(gfx *s, int x, int y)             /* what was on is off, what was off is on */
{
    int c;
    for (c = 0; c < 4; c++) {
        if (c & 1) g_rect(s, x + 1 + c * 4, y + 3, 3, 4, 1), g_fill(s, x + 1 + c * 4, y + 11, 3, 4, 1);
        else g_fill(s, x + 1 + c * 4, y + 3, 3, 4, 1), g_rect(s, x + 1 + c * 4, y + 11, 3, 4, 1);
    }
}
static void ic_density(gfx *s, int x, int y)            /* many, thinning to few */
{
    static const int8_t N[5] = { 5, 4, 3, 2, 1 };
    int c, r;
    for (c = 0; c < 5; c++)
        for (r = 0; r < N[c]; r++)
            g_fill(s, x + 1 + c * 3 + (c > 2 ? c - 2 : 0), y + 14 - r * 3, 2, 2, 1);
}

typedef void (*icon_fn)(gfx *, int, int);

static icon_fn chain_icon(int t, int dv)
{
    static const icon_fn FX[IN_N] = { ic_plug, ic_drive, ic_crush, ic_filter, ic_comp, ic_eq, ic_trem, ic_chorus, ic_gate, ic_delay, ic_reverb, ic_lofi };
    const int slot = DV_INS_SLOT(dv);
    if (slot >= 0)
        return P.t[t].ins[slot] < IN_N ? FX[P.t[t].ins[slot]] : ic_plug;
    switch (dv) {
    case DV_PADS: return ic_pads;
    case DV_SEQ: return c_tumbling(t) ? ic_tumble : P.t[t].seq == SQ_LANES && P.t[t].type == TY_KIT ? ic_lanes : ic_seq;
    case DV_SOUND: return P.t[t].type == TY_SYNTH ? ic_synth : P.t[t].type == TY_KIT ? ic_kit : ic_sampler;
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

/* the belt (3.5): it has the whole screen while the wheel turns; the choice stays in the middle. A box whose device is
 * switched off is struck through (struck: a mark a box, or 0) */
static void belt(gfx *s, icon_fn *icons, int n, int sel, float off, const char *name, const uint8_t *struck)
{
    const int o = (int)lroundf(off), moving = o > 1 || o < -1, x1 = GW;
    int i, x;
    for (i = 0; i < n; i++) {
        const int d = i - sel;
        if (!moving && d == 0) {
            big(s, icons[i], 46, 1);
            if (struck && struck[i])
                g_line(s, 46, 36, 81, 1, 1), g_line(s, 47, 37, 82, 2, 1), g_line(s, 46, 35, 80, 1, 1);
            g_inv(s, 45, 0, 38, 38);
            continue;
        }
        x = moving ? 55 + d * 22 + o : 55 + d * 22 + (d > 0 ? 10 : -10);
        if (x >= 0 && x + 17 <= x1 - 2) {
            icons[i](s, x, 20);
            if (struck && struck[i])
                g_line(s, x, 37, x + 17, 20, 1), g_line(s, x, 36, x + 16, 20, 1);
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

static int draw_enc(gfx *s)
{
    fd_target g;
    char num[16], unit[8], sp[64], val[16], lab[11];
    float v;
    if (!c_target(C.pop_enc, &g))
        return 0;
    v = c_target_get(&g);
    par_text(g.p, v, num, unit, sp);
    snprintf(lab, sizeof lab, "%s", g.p->label);        /* NAME: 2x, 10 characters */
    g_text(s, 1, 1, lab, 1, 2);
    env_said(&g);
    fd_icon_big(s, g.p->picto, par_norm(g.p, v), v, anim_ph(), g.track);   /* ICON: the page's, each dot doubled */
    fd_icon_env(-1, 0);
    snprintf(val, sizeof val, "%s%s%s", num, unit[0] ? " " : "", unit);     /* VALUE: 10 characters with its unit */
    if (g_textw(val, 2) > 124)
        snprintf(val, sizeof val, "%s%s", num, unit);
    val[10] = 0;
    g_fill(s, 0, 48, GW, 16, 1);
    g_text(s, 2, 49, val, 0, 2);
    return 1;
}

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
    static const char *const TY[TY_N] = { "SYNTH", "SAMPLR", "KIT" };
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
        if (P.t[C.trk].type == TY_KIT) snprintf(nm, sizeof nm, "P%d", c->n[idx[i]].pitch - 35);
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
        if (i == shown)
            g_rect(s, x - 1, y - 2, 9, 15, 1), g_hl(s, x, y + 14, 7, 1);
        if (i == pp)
            g_inv(s, x + 2, y + 3, 3, 5);
    }
    {
        const int full = c->len / 16, rest = c->len % 16;
        if (!full) snprintf(b, sizeof b, "%d STEP%s", rest, rest > 1 ? "S" : "");
        else if (rest) snprintf(b, sizeof b, "%d PAGE%s + %d", full, full > 1 ? "S" : "", rest);
        else snprintf(b, sizeof b, "%d PAGE%s", full, full > 1 ? "S" : "");
    }
    g_fit(s, 2, 24, 124, b, 1, 2);
    snprintf(b, sizeof b, "%s %s", FD_SPEED_NAME[c->speed & 7], c->feel ? "TRIPLET" : "");
    SM(s, 2, 43, b);
    {                                                   /* the last page's 16 steps: where the loop ends */
        const int ll = m_clip_lastlen(c);
        for (i = 0; i < 16; i++) {
            if (i < ll) g_fill(s, i * 8 + 1, 55, 5, 5, 1);
            else g_set(s, i * 8 + 3, 57, 1);
        }
    }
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
    const uint32_t since = C.now - C.br.moved;
    const int slide = C.br.dir && since < 100u ? C.br.dir * (int)(20u * (100u - since) * (100u - since) / 10000u) : 0;
    int i, k2;
    for (i = -2; i <= 2; i++) {
        const int k = C.ov_sel + i, y = 24 + i * 20 + slide;
        int x = 22;
        if (k < 0 || k >= C.ov_n || y < -14 || y > GH)
            continue;
        c_ov_item(k, b, sizeof b);
        for (k2 = 0; b[k2] && k2 < 47; k2++)
            up[k2] = (char)toupper((unsigned char)b[k2]);
        up[k2] = 0;
        if (i == 0 && !slide) {                         /* the chosen one, at rest: all of its name, in time */
            const int w = g_textw(up, 2), over = w - (GW - 22);
            if (over > 0) {
                const uint32_t run = (uint32_t)over * 40u, t = since % (2000u + run);     /* 25 dots a second */
                x -= t < 1000u ? 0 : t < 1000u + run ? (int)((t - 1000u) / 40u) : over;
            }
            g_text(s, x, y, up, 1, 2);
        } else {
            up[9] = 0;
            g_text(s, x, y, up, 1, 2);
        }
    }
    g_fill(s, 0, 20, 21, 22, 0);                        /* the picture's place, clear of the names that ran under it */
    {
        const int kind = c_browse_kind(C.ov_sel), cy = 31;
        if (kind == 0 || kind == 1) {                   /* Back, or a folder: a filled triangle */
            for (i = 0; i < 7; i++)
                g_vl(s, kind == 0 ? 6 + i : 14 - i, cy - i, 2 * i + 1, 1);
        } else if (kind == 2) {                         /* a sound: its wave when the pad holds it, bars of no sound's until then */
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

static void draw_list(gfx *s)
{
    char b[48];
    int i;
    for (i = -1; i <= 1; i++) {
        const int k = C.ov_sel + i, y = 22 + i * 20;
        if (k < 0 || k >= C.ov_n)
            continue;
        c_ov_item(k, b, sizeof b);
        if (i == 0) {
            g_fill(s, 0, y - 2, GW, 18, 1);
            g_fit(s, 3, y, 122, b, 0, 2);
        } else
            g_fit(s, 3, y, 122, b, 1, 2);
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
    char name[12];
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
    snprintf(name, sizeof name, "%c: %s", 'A' + C.spg - SP_RA, dev_fx(DV_DELAY + P.ret[C.spg - SP_RA] % 3)->name);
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


    for (t = 0; t < FD_NT; t++) {
        const int x = t * 16 + 2, h = 40, lv = (int)(sqrtf(d_meter(t) > 1 ? 1 : d_meter(t)) * (float)h);
        const float v = dev_get(t, DV_MIX, C.spg == SP_TRACK ? g_track_par : MX_LEVEL + C.spg - SP_LEVEL);
        g_rect(s, x, 2, 9, h + 2, 1);
        g_fill(s, x + 2, 3 + h - lv, 5, lv, 1);
        g_hl(s, x - 1, 3 + h - (int)(v * (float)h), 11, 1);            /* the value's mark */
        if (t == C.trk)
            g_hl(s, x, 46, 9, 1), g_hl(s, x, 47, 9, 1);
        if (P.t[t].mute)
            g_line(s, x, 2, x + 8, h + 3, 1);
        if (Q.tr[t].clip >= 0 && Q.playing)
            g_fill(s, x + 12, 40, 2, 4, 1);
    }
    for (i = 0; i < FD_NC; i++) {                       /* the sixteen scenes; the four on the pads underlined */
        int any = 0;
        for (t = 0; t < FD_NT; t++)
            any |= c_clip_has(t, i);
        if (c_scene_playing(i)) g_fill(s, i * 8 + 1, 52, 5, 5, 1);
        else if (any) g_rect(s, i * 8 + 1, 52, 5, 5, 1);
        else g_set(s, i * 8 + 3, 54, 1);
        if (i >= C.scene_top && i < C.scene_top + 4)
            g_hl(s, i * 8, 59, 7, 1);
    }
}

/* ------------------------------------------------------------------ inside a device: a page's own picture */
/* Inside a device the steps row is gone (the steps are on the surface) and the page has the screen down to its name
 * line. A page that is one thing is drawn as that thing, large, and moves as its knobs turn; the others keep their
 * eight pictograms. */
#define IN_Y 48                                         /* the name line, inside a device */

static float page_val(int id, float dflt)               /* a value of the page shown, 0..1, as the knobs have it now */
{
    const fd_page *pg = c_page(0);
    fd_target g;
    int i;
    for (i = 0; pg && i < pg->n; i++)
        if (pg->ids[i] == id && c_target(i, &g))
            return par_norm(g.p, c_target_get(&g));
    return dflt;
}

static float page_live(int id, float dflt)              /* the same, as the sound is using it now: modulation and
                                                           locks move it, but never while its knob is touched */
{
    const fd_page *pg = c_page(0);
    fd_target g;
    int i;
    for (i = 0; pg && i < pg->n; i++)
        if (pg->ids[i] == id && c_target(i, &g)) {
            if (g.dv != DV_SOUND || c_held_steps(0) || (C.pop == POP_ENC && C.pop_enc == i))
                return par_norm(g.p, c_target_get(&g));
            return par_norm(g.p, d_live(g.track, g.p->id));
        }
    return dflt;
}

/* an envelope in a box of w x h dots: attack, decay and release take up to a quarter of the width each */
static void env_shape(gfx *s, int x, int y, int w, int h, float a, float d, float su, float r, int amp)
{
    const int hold = w / 6, seg = (w - 6 - hold) / 3, base = y + h - 1;   /* the times by their root: short ones show */
    const int x1 = x + 2 + (int)(sqrtf(a) * (float)seg), x2 = x1 + 2 + (int)(sqrtf(d) * (float)seg), x3 = x2 + hold,
              x4 = x3 + 2 + (int)(sqrtf(r) * (float)seg), ys = y + (int)((1 - su) * (float)(h - 1));
    int k;
    for (k = 0; k < 2; k++) {                           /* two dots thick */
        g_line(s, x, base - k, x1, y - k + 1, 1);
        g_line(s, x1, y - k + 1, x2, ys - k + 1 > base ? base : ys - k + 1, 1);
        g_hl(s, x2, (ys + 1 > base ? base : ys + 1) - k, x3 - x2 + 1, 1);
        g_line(s, x3, (ys + 1 > base ? base : ys + 1) - k, x4, base - k, 1);
    }
    g_dots(s, x, base + 2, w, 3);
    {                                                   /* the newest note's place on it, riding the line */
        float l, f;
        int px, py;
        const int st = d_env(C.trk, amp, &l);
        if (st < 0 || (st == 2 && l < 0.01f))
            return;
        l = l < 0 ? 0 : l > 1 ? 1 : l;
        if (st == 0) f = l, px = x + (int)(f * (float)(x1 - x));
        else if (st == 1) {
            f = su < 0.99f ? (1 - l) / (1 - su) : 1;
            px = f > 0.97f ? x2 + hold / 2 : x1 + (int)((f < 0 ? 0 : f) * (float)(x2 - x1));
        } else {
            f = su > 0.01f ? 1 - l / su : 1;
            px = x3 + (int)((f < 0 ? 0 : f > 1 ? 1 : f) * (float)(x4 - x3));
        }
        py = base - (int)(l * (float)(h - 1));
        g_fill(s, px - 2, py - 2, 5, 5, 0);
        g_rect(s, px - 2, py - 2, 5, 5, 1);
    }
}

/* a low-pass filter as spaced bars over ten octaves: the corner at the cutoff, the peak as tall as the resonance */
static void filter_bars(gfx *s, int x, int y, int w, int h, float cut, float res, float set, float env)
{
    const int n = w / 3;
    const float q = 0.7f + res * 9.0f;
    int k;
    for (k = 0; k < n; k++) {
        const float r = powf(2.0f, ((float)k / (float)(n - 1) - cut) * 10.0f);
        const float m = 1.0f / sqrtf((1 - r * r) * (1 - r * r) + (r / q) * (r / q));
        float db = 20.0f * log10f(m < 0.0001f ? 0.0001f : m);
        int bh;
        db = db < -30 ? -30 : db > 18 ? 18 : db;
        bh = 1 + (int)((db + 30) / 48 * (float)(h - 1));
        g_fill(s, x + k * 3, y + h - bh, 2, bh, 1);
    }
    g_vl(s, x + (int)(set * (float)(n - 1)) * 3, y - 3, 2, 1);   /* where the knob has the corner: a fixed tick */
    if (env > 0.02f || env < -0.02f) {                  /* where the envelope takes it, as a dot above */
        float c2 = set + env * 0.76f;                    /* seven octaves of the 9.2 drawn */
        c2 = c2 < 0 ? 0 : c2 > 1 ? 1 : c2;
        g_fill(s, x + (int)(c2 * (float)(n - 1)) * 3, y - 6, 2, 2, 1);
    }
}

static int draw_scene(gfx *s, const fd_dev *d, const fd_page *pg)
{
    if (strcmp(d->name, "SUB"))
        return 0;
    if (!strcmp(pg->name, "FILTER")) {
        filter_bars(s, 1, 10, 62, 33, page_live(SY_CUT, 0.5f), page_live(SY_RES, 0), page_val(SY_CUT, 0.5f),
                    page_live(SY_ENV, 0.5f) * 2 - 1);
        env_shape(s, 68, 9, 58, 32, page_live(SY_FA, 0), page_live(SY_FD, 0.3f), page_live(SY_FS, 0.5f), page_live(SY_FR, 0.3f), 0);
        return 1;
    }
    if (!strcmp(pg->name, "AMP")) {
        const int lv = (int)(page_live(SY_LEVEL, 0.8f) * 32);
        env_shape(s, 2, 9, 100, 32, page_live(SY_AA, 0), page_live(SY_AD, 0.3f), page_live(SY_AS, 0.5f), page_live(SY_AR, 0.3f), 1);
        g_rect(s, 112, 8, 12, 35, 1);
        g_fill(s, 114, 41 - lv, 8, lv, 1);
        return 1;
    }
    return 0;
}

static void draw_front(gfx *s)                          /* the sampler's front item: its sample. An audio track's: the sound its chosen clip plays */
{
    const int t = C.trk, audio = P.t[t].type == TY_AUDIO, slot = audio ? c_clip()->au - 1 : P.t[t].type == TY_KIT ? P.t[t].pad_sel & (FD_NPAD - 1) : 0;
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
static void draw_sampling(gfx *s)
{
    const int t = C.trk, blink = (int)((C.now / 250u) & 1u);
    const fd_rec *q = rc_get();
    const int busy = c_rec_busy(), mine = busy && q->t == t, turning = q->state == RC_ON || q->state == RC_END;
    const float ph = turning ? (float)(C.now % 1500u) / 1500.0f : 0.08f;
    const float lv = C.rec_src == RS_MIX ? d_meter(FD_NT) : rc_in_peak();
    char b[16];
    int i;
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
    return P.t[t].type == TY_KIT ? (m_kit_both(&P.t[t]) ? "32 PADS" : "16 PADS") : FD_LAYOUT_NAME[P.t[t].layout % LY_N];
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
    if (held_step() >= 0 && (C.trig_view || !C.indev[t])) {   /* a step held: the icons shorter, the step card */
        icons8(s, 1, 15);
        step_card(s, 36);
    } else if (C.trig_view) {                           /* TRIG, stayed after the step was let go */
        icons8(s, 1, 15);
        page_name(s, "TRIG", 36);
    } else if (C.pads_view) {                           /* the pad layout's page: a layer, like a device's page */
        icons8(s, 6, 19);
        page_name(s, layout_name(t), IN_Y);
        corner(s);
        return;
    } else if (!C.indev[t] && C.dev[t] == DV_ADD) {     /* the +: nothing here yet to turn. A press lists the effects */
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
    } else if (!C.indev[t]) {                           /* the chain at rest: the main page as eight icons, no words;
                                                           the belt says which device, a touch what an icon is */
        icons8(s, 1, 23);
    } else if (C.page[t][C.dev[t]] < 0) {
        draw_front(s);
        return;
    } else {
        const int pg = C.page[t][C.dev[t]];             /* inside a device: the page has the screen, no steps row */
        marks(s, d->npage, pg, 1, d->front, 0);
        if (!draw_scene(s, d, &d->page[pg]))
            icons8(s, 6, 19);
        page_name(s, page_title(t, d, pg), IN_Y);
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
    if (C.mode != MODE_NOTE || C.mixer || C.ov)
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
    if (C.now < C.toast_until) {                        /* a message: the whole screen for a second */
        if (C.toast[1][0]) {
            g_fit(s, 64 - (g_textw(C.toast[0], 2) > 124 ? g_textw(C.toast[0], 1) : g_textw(C.toast[0], 2)) / 2, 14, 124, C.toast[0], 1, 2);
            g_fit(s, 64 - (g_textw(C.toast[1], 2) > 124 ? g_textw(C.toast[1], 1) : g_textw(C.toast[1], 2)) / 2, 34, 124, C.toast[1], 1, 2);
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
    if (C.ov == OV_TOOLS) {                             /* Tools is a belt (3.5): a picture a tool, the one in the middle named with how much */
        static icon_fn ic[TOOL_N] = { ic_euclid, ic_rotate, ic_shift, ic_reverse, ic_invert, ic_density };
        char b[24];
        c_tool_text(C.ov_sel, b, sizeof b);
        belt(s, ic, TOOL_N, C.ov_sel, C.tbelt_off, b, 0);
        return;
    }
    if (C.ov) {
        if (C.ov == OV_BROWSE) draw_browse(s);
        else draw_list(s);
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
            ic[SP_RA] = RET[P.ret[0] % 3], ic[SP_RB] = RET[P.ret[1] % 3];
            belt(s, ic, SP_N, C.spg, C.sbelt_off, SP_NAME[C.spg], 0);
        } else {
            draw_session(s);
            corner(s);
        }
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
    if (C.sampling) {
        static const char *const FROM[RS_N] = { "the input", "the input's left side", "the input's right side", "the mix" };
        const fd_rec *q = rc_get();
        if (c_rec_busy())
            snprintf(out, (size_t)cap, "Sampling. Recording %s into clip %d. Press a pad to end it", FROM[q->src % RS_N], q->c + 1);
        else
            snprintf(out, (size_t)cap, "Sampling, %s%s. Track %d, %s, clip %d. Press a pad to record into its clip", FROM[C.rec_src % RS_N],
                     k->ain ? ", heard through the track" : "", t + 1, k->name, k->clip_sel + 1);
        return;
    }
    if ((C.mode == MODE_SESSION || C.mixer) && (C.spg == SP_RA || C.spg == SP_RB)) {
        snprintf(out, (size_t)cap, "Return %c, %s", 'A' + C.spg - SP_RA, dev_fx(DV_DELAY + P.ret[C.spg - SP_RA] % 3)->say);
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
        snprintf(out, (size_t)cap, "Track %d, pad layout, %s", t + 1, m_kit_both(k) ? "32 pads: bank 1 on the left, bank 2 on the right" : "16 pads on the left, and the chosen pad at 16 strengths on the right");
        return;
    }
    if (C.pads_view) { snprintf(out, (size_t)cap, "Track %d, pad layout, %s", t + 1, layout_name(t)); return; }
    if (!C.indev[t] && C.dev[t] == DV_SEQ && c_tumbling(t)) {
        const int n = c_clip()->tn;
        if (n) snprintf(out, (size_t)cap, "Track %d, %s. Tumble sequencer, %d note%s in it%s", t + 1, k->name, n, n == 1 ? "" : "s", c_dev_off(t, DV_SEQ) ? ", off" : "");
        else snprintf(out, (size_t)cap, "Track %d, %s. Tumble sequencer, empty. Play a pad to drop a note in", t + 1, k->name);
        return;
    }
    if (!C.indev[t])
        snprintf(out, (size_t)cap, "Track %d, %s, %s. %s%s", t + 1, k->name, FD_TYPE_NAME[k->type], d->say, c_dev_off(t, C.dev[t]) ? ", off" : "");
    else if (C.page[t][C.dev[t]] < 0 && k->type == TY_AUDIO)
        snprintf(out, (size_t)cap, "%s, clip %d's sound, %s. Press to choose one", d->say, k->clip_sel + 1, c_clip()->au ? d_sample_name(t, c_clip()->au - 1) : "none");
    else if (C.page[t][C.dev[t]] < 0)
        snprintf(out, (size_t)cap, "%s, sample, %s", d->say, d_sample_name(t, k->type == TY_KIT ? k->pad_sel & (FD_NPAD - 1) : 0));
    else if (c_pad_page(t))
        snprintf(out, (size_t)cap, "Pad %d, %s. Its level, pan, sends, way in and choke group. Page %d of %d", (k->pad_sel & (FD_NPAD - 1)) + 1,
                 c_pad_name(t, k->pad_sel), C.page[t][C.dev[t]] + 1, d->npage);
    else
        snprintf(out, (size_t)cap, "%s, %s, page %d of %d", d->say, d->page[C.page[t][C.dev[t]]].name,
                 C.page[t][C.dev[t]] + 1, d->npage);
}
