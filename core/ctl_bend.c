/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* The control layer (core/ctl_core.c), its part: the pitch bend on the pads' left column (docs/M0-AUDIT.md 793, 795).
 * The pad layouts' list has two knobs, PAD BEND and BEND RANGE: tried on the pads as the layout is, kept or put back
 * with it. With PAD BEND on, the column's four pads are places a bend goes to, as the mixer's PAN column is: held, it
 * goes there, the harder the faster; let go, it springs back. A bend is never left behind: whatever takes the pads
 * away while one is held lets it go.
 * What the parts share is in core/ctl_int.h */
#include "ctl_int.h"

/* ------------------------------------------------------------------ the list's two knobs */
static uint8_t g_was[2];                                /* PAD BEND and BEND RANGE as the list opened (the layout is C.lay_was) */

/* why PAD BEND or BEND RANGE does nothing on this track as it stands: the card's word, and what is said. 0: it does */
const char *c_bend_idle(int t, int id, const char **why)
{
    const fd_track *k = &P.t[t];
    const char *w = 0, *s = 0;
    if (id != PD_BEND && id != PD_RANGE)
        return 0;
    if (k->type == TY_KIT) w = "NOT ON A KIT", s = "Not on a kit";
    else if (k->type == TY_AUDIO) w = "NOT ON AUDIO", s = "Not on an audio track";
    else if (k->type == TY_EMPTY) w = "EMPTY TRACK", s = "Not on an empty track";
    else if (!m_bends(k)) w = "THIS DEVICE DOES NOT BEND", s = "This device does not bend";
    else if (id == PD_BEND && m_own_layout(k)) w = k->engine == EN_STRUM ? "NOT ON STRUM" : "NOT ON TANKS", s = k->engine == EN_STRUM ? "Not on STRUM" : "Not on TANKS";
    if (why)
        *why = s;
    return w;
}
/* knobs 1 and 2 while the layouts are listed */
int c_bend_target(int i, fd_target *o)
{
    if (i != 0 && i != 1)
        return 0;
    o->track = C.trk, o->dv = DV_PADS, o->d = dev_pads_keys(C.trk), o->trig = 0, o->p = dev_param(o->d, i ? PD_RANGE : PD_BEND);
    return o->p != 0;
}
void lay_seen(void) { g_was[0] = (uint8_t)dev_get(C.trk, DV_PADS, PD_BEND), g_was[1] = (uint8_t)dev_get(C.trk, DV_PADS, PD_RANGE); }     /* the list opens */
void lay_back(void)                                     /* it is left: the pads as they were before it opened, with no step of undo */
{
    const int t = C.trk;
    g_keep = 0;
    if ((int)dev_get(t, DV_PADS, PD_LAYOUT) != C.lay_was)
        param(t, DV_PADS, PD_LAYOUT, (float)C.lay_was, -1);
    if (c_bend_idle(t, PD_RANGE, 0))
        return;
    if ((int)dev_get(t, DV_PADS, PD_BEND) != g_was[0])
        param(t, DV_PADS, PD_BEND, g_was[0], -1);
    if ((int)dev_get(t, DV_PADS, PD_RANGE) != g_was[1])
        param(t, DV_PADS, PD_RANGE, g_was[1], -1);
}
void lay_keep(void)                                     /* .. it is kept: the three are one step of undo, from what was before it opened */
{
    static const uint8_t ID[3] = { PD_LAYOUT, PD_BEND, PD_RANGE };
    const int t = C.trk;
    float now[3];
    int i, named = 0;
    for (i = 0; i < 3; i++)
        now[i] = dev_get(t, DV_PADS, ID[i]);
    lay_back();
    for (i = 0; i < 3; i++)
        if (dev_get(t, DV_PADS, ID[i]) != now[i]) {
            if (!named)
                keep("PADS"), named = 1;
            param(t, DV_PADS, ID[i], now[i], -1);
            g_keep = 0;
        }
}

/* ------------------------------------------------------------------ the column */
#define BC_SLOW 600.0f                                  /* from rest to an end: ms at the lightest .. */
#define BC_FAST 40.0f                                   /* .. and pressed as hard as can be */
#define BC_PAIR_MS 30u                                  /* a pad let go: the other of two is where it goes after so long. The last let go: another found in that time is a finger that slid */
#define BC_BACK_MS 80                                   /* let go, it is back at rest after so long, that wait counted */
static struct {
    uint8_t on, down, press[4], t, mode;                /* on: a bend of the pads' is out, on track t; down: the pads held, a bit a pad from the bottom */
    int ov, ms;                                         /* the list that was open as it began; how fast it was sent */
    uint32_t at[4], n, wait;
    float to;                                           /* where it was sent */
} B;

int c_bend_col(int t)                                   /* the pads are played, and their left column bends */
{
    return !(C.ov && C.ov != OV_LAYOUT) && !C.sampling && !C.grab && C.mode == MODE_NOTE && !c_loop_mode() && !c_sview() && !c_arr() && !c_fad() && c_stut(t) < 0 && m_pad_bend(&P.t[t]);
}
static float bc_target(int *press)                      /* where the pads held want it, 0..1; how hard, 0..127: as the PAN page has it (fad_target) */
{
    static const float ONE[4] = { 0, 0.25f, 0.75f, 1 }, TWO[3] = { 0.125f, 0.5f, 0.875f };
    int i, top = -1, by = -1;
    for (i = 0; i < 4; i++)
        if ((B.down >> i & 1) && (top < 0 || B.at[i] > B.at[top]))
            top = i;
    for (i = top - 1; i <= top + 1; i += 2)
        if (i >= 0 && i < 4 && (B.down >> i & 1) && (by < 0 || B.at[i] > B.at[by]))
            by = i;
    *press = B.press[top];
    if (by < 0)
        return ONE[top];
    if (B.press[by] > *press)
        *press = B.press[by];
    return TWO[by < top ? by : top];
}
static void bc_free(int ms)
{
    cmd(FC_EXPR, B.t, -1, XS_BEND, -ms, 0, 0.5f);
    B.on = B.down = 0;
}
void bc_tick(void)
{
    float to;
    int press, ms;
    if (!B.on)
        return;
    if (B.t != C.trk || B.ov != C.ov || B.mode != C.mode || !c_bend_col(B.t)) {        /* the pads are another's, or another thing's: it is let go, whatever the hand still holds */
        bc_free(BC_BACK_MS);
        return;
    }
    if (C.now < B.wait)
        return;
    if (!B.down) {
        bc_free(BC_BACK_MS - (int)BC_PAIR_MS);
        return;
    }
    to = bc_target(&press);
    ms = (int)(1 / (1 / BC_SLOW + (1 / BC_FAST - 1 / BC_SLOW) * (float)press / 127.0f) + 0.5f);        /* (the speed goes evenly with the pressure, as the mixer's does) */
    if (to == B.to && (ms == B.ms || (press && abs(ms - B.ms) * 20 < B.ms)))       /* (a pad tells its pressure many times a second: a change under a twentieth is not sent) */
        return;
    if (cmd(FC_EXPR, B.t, -1, XS_BEND, ms, 0, to))
        B.to = to, B.ms = ms;
}
int bc_down(int pad)                                    /* 1: it is the column's: no note */
{
    const int r = pad / 8;
    if (pad % 8 || !c_bend_col(C.trk))
        return 0;
    if (c_shift() || C.del.down || c_held_steps(0))     /* it holds no notes: nothing to put on a step, to delete or to choose */
        return 1;
    if (B.on && B.t != C.trk)
        bc_free(BC_BACK_MS);
    if (!B.on)
        B.on = 1, B.down = 0, B.t = (uint8_t)C.trk, B.ov = C.ov, B.mode = (uint8_t)C.mode, B.to = -1, B.ms = 0;
    B.down |= (uint8_t)(1u << r), B.press[r] = 0, B.at[r] = ++B.n, B.wait = 0;
    bc_tick();
    return 1;
}
int bc_up(int pad)                                      /* 1: it was held as a bend */
{
    const int r = pad / 8;
    if (pad % 8 || !B.on || !(B.down >> r & 1))
        return 0;
    B.down &= (uint8_t)~(1u << r), B.wait = C.now + BC_PAIR_MS;
    return 1;
}
int bc_press(int pad, int v)
{
    if (pad % 8 || !B.on || !(B.down >> (pad / 8) & 1))
        return 0;
    B.press[pad / 8] = (uint8_t)(v & 127);
    bc_tick();
    return 1;
}
/* The column's lights: the bend itself, whoever bends it. At rest the middle two lit and the ends dim; up lights the
 * upper two and down the lower two, the inner first and then the outer, the brighter the further it is */
int c_bend_rgb(int pad, int rgb[3])
{
    static const uint8_t LV[3][3] = { { 16, 32, 79 }, { 43, 82, 214 }, { 111, 149, 255 } };        /* dim, lit, bright */
    const int r = pad / 8;
    float d, f;
    int i, a;
    if (pad % 8 || !c_bend_col(C.trk))
        return 0;
    d = (md_expr(C.trk, XS_BEND) - 0.5f) * 2;
    if (fabsf(d) < 0.02f)
        f = r == 1 || r == 2 ? 1 : 0;
    else if ((d > 0) != (r >= 2))
        f = 0;
    else {
        d = fabsf(d);
        f = r == 1 || r == 2 ? 1 + 2 * d : d < 0.5f ? 0 : 4 * d - 2;
        f = f > 2 ? 2 : f;
    }
    a = f >= 2 ? 1 : (int)f, f -= (float)a;
    for (i = 0; i < 3; i++)
        rgb[i] = (int)lroundf((float)LV[a][i] + f * (float)(LV[a + 1][i] - LV[a][i]));
    return 1;
}
