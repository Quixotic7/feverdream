/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* The control layer (core/ctl_core.c), its part: the arranger's lanes on the Move (docs/mockups/arranger-move/NOTES.md "Automation lanes:
 * the first version", M0-AUDIT 623). One lane of the chosen row, large, over the same bars as the pads; the wheel walks them. A step held
 * and knob 1: a point there; a later step pressed: a ramp, whose end is knob 1 and whose BEND is knob 2. The pads draw: a column is a
 * pad's time, a row a quarter of the range, how hard the press the height inside it. What is held is heard as it turns, and all of a hold
 * is one step of undo: its first change begins it, the rest go on with it (FD_CF_CONT). ctl_arr.c is the rest */
#include "ctl_int.h"
int fd_ctl_cmd(const fd_cmd *k, const void *blob, int nblob, fd_reply *r);

static int hrow(void) { return c_arr_row() < FD_NT ? c_arr_row() : FD_NT + (c_arr_row() - FD_NT) % 3; }
static int lanes(arr_lane *o, int max)                          /* the mixer's always, with points or without; then every device value that has one */
{
    static const char *const N[5] = { "LEVEL", "PAN", "SEND A", "SEND B", "MUTE" }, *const W[5] = { "Level", "Pan", "Send A", "Send B", "Mute" };
    const int h = hrow(), s = h - FD_NT;
    fd_tline *tl = m_tl(&P, h);
    int i, n = 0;
    for (i = 0; i <= MX_LMUTE && n < max; i++) {
        if (h >= FD_NT && (i == MX_S1 || i == MX_S2 || (s == 2 && i != MX_LEVEL)))     /* a return: its level, pan and mute; the master its level */
            continue;
        o[n].inst = 0, o[n].param = i, o[n].lane = m_al_find(tl, 0, i), o[n].jump = i == MX_LMUTE;
        o[n].p = i == MX_LMUTE ? 0 : h < FD_NT ? &dev_of(h, DV_MIX)->par[i] : &dev_of(C.trk, DV_SMIX0 + s)->par[i];
        snprintf(o[n].name, sizeof o[n].name, "%s", N[i]), snprintf(o[n].say, sizeof o[n].say, "%s", W[i]);
        n++;
    }
    for (i = 0; i < tl->nal && n < max; i++) {
        const fd_param *p = tl->al[i].inst ? m_lane_param(&P, h, tl->al[i].inst, tl->al[i].param) : 0;
        if (!p)                                                 /* (the mixer's, above; or its device is gone: it plays nothing) */
            continue;
        o[n].inst = tl->al[i].inst, o[n].param = tl->al[i].param, o[n].lane = i, o[n].jump = tl->al[i].jump, o[n].p = p;
        snprintf(o[n].name, sizeof o[n].name, "%.10s", p->label), snprintf(o[n].say, sizeof o[n].say, "%.31s", p->name);
        n++;
    }
    return n;
}
int c_arr_laning(void) { return c_arr() && C.ln_on; }
int c_arr_lane(arr_lane *o)
{
    static arr_lane l[FD_NAL + 5];
    const int n = lanes(l, FD_NAL + 5);
    if (C.ln_sel >= n) C.ln_sel = n - 1;
    if (C.ln_sel < 0) C.ln_sel = 0;
    *o = l[C.ln_sel];
    return n;
}
static float now_of(const arr_lane *l)                          /* what the value stands at, as it is kept */
{
    const int h = hrow();
    fd_inst in;
    if (l->inst)
        return r_find(&P, h < FD_NT ? h : -1, l->inst, &in) && in.p && l->param < in.np ? in.p[l->param] : l->p->def;
    if (l->param == MX_LMUTE)
        return h < FD_NT ? P.t[h].mute != 0 : (float)(P.rmute >> (h - FD_NT) & 1);
    return h < FD_NT ? dev_get(h, DV_MIX, l->param) : dev_get(C.trk, DV_SMIX0 + h - FD_NT, l->param);
}
static float norm(const arr_lane *l, float v) { return l->p ? par_norm(l->p, v) : v; }
static float kept(const arr_lane *l, float n)                   /* 0..1 of its range, as it is kept */
{
    n = clampf(n, 0, 1);
    return !l->p ? (n >= 0.5f ? 1.0f : 0.0f) : l->p->kind == K_CONT ? n : (float)(int)lroundf(l->p->min + n * (float)(l->p->max - l->p->min));
}
static float at_of(const arr_lane *l, int p16)                  /* what the lane holds there; with no points, what the value stands at */
{
    int has = 0;
    const float v = l->lane >= 0 ? m_apt_value(m_tl(&P, hrow()), l->lane, (float)p16, l->jump, &has) : 0;
    return has ? v : now_of(l);
}
float c_arr_lane_at(const arr_lane *l, float p16, int *has)
{
    *has = 0;
    return l->lane < 0 ? 0 : norm(l, m_apt_value(m_tl(&P, hrow()), l->lane, p16, l->jump, has));
}
/* its points in order of time, whatever order they are stored in (decided 24, 673): the last before the pads' bars to the first after. Sorted by place, a byte at
 * a time: as long as there are points, however they lie */
static int lane_pts(const arr_lane *l, int *at, float *v)
{
    static uint32_t key[2][FD_NAPT];                            /* (place, and number under it) */
    const fd_tline *tl = m_tl(&P, hrow());
    const int a = C.arr_at / 4, b = (C.arr_at + 16 * c_arr_step()) / 4;
    int i, n = 0, before = -1, after = -1, sorted = 1, sh, k = 0;
    if (l->lane < 0)
        return 0;
    for (i = 0; i < tl->napt; i++)
        if (tl->apt[i].lane == l->lane) {
            if (tl->apt[i].pos < a && (before < 0 || tl->apt[i].pos > tl->apt[before].pos)) before = i;
            if (tl->apt[i].pos > b && (after < 0 || tl->apt[i].pos < tl->apt[after].pos)) after = i;
        }
    for (i = 0; i < tl->napt; i++) {
        if (tl->apt[i].lane != l->lane || ((tl->apt[i].pos < a || tl->apt[i].pos > b) && i != before && i != after))
            continue;
        key[0][n] = (uint32_t)tl->apt[i].pos << 16 | (uint32_t)i;
        sorted &= !n || key[0][n] > key[0][n - 1];
        n++;
    }
    for (sh = 16; !sorted && sh < 32; sh += 8, k ^= 1) {
        int from[257] = { 0 };
        for (i = 0; i < n; i++) from[(key[k][i] >> sh & 255) + 1]++;
        for (i = 0; i < 256; i++) from[i + 1] += from[i];
        for (i = 0; i < n; i++) key[k ^ 1][from[key[k][i] >> sh & 255]++] = key[k][i];
    }
    for (i = 0; i < n; i++)
        at[i] = (int)(key[k][i] >> 16), v[i] = norm(l, tl->apt[key[k][i] & 0xffff].v);
    return n;
}
/* the lane shown, worked out once a frame, for the screen and the lights (674): asked for first, and kept until c_arr_lane_over, which the lights call when the
 * frame is done. Nothing changes the project between them: both are drawn under one hold of the lock */
static arr_lane_view g_view;
static int g_view_ok;
const arr_lane_view *c_arr_lane_now(void)
{
    if (!g_view_ok)
        c_arr_lane(&g_view.l), g_view.n = lane_pts(&g_view.l, g_view.at, g_view.v), g_view_ok = 1;
    return &g_view;
}
void c_arr_lane_over(void) { g_view_ok = 0; }
static int npts(const arr_lane *l)
{
    const fd_tline *tl = m_tl(&P, hrow());
    int i, n = 0;
    for (i = 0; i < tl->napt; i++)
        n += l->lane >= 0 && tl->apt[i].lane == l->lane;
    return n;
}

/* ------------------------------------------------------------------ words and cards */
void arrl_words(char *out, int cap)                             /* "Level, track 2, 3 points" */
{
    arr_lane l;
    char r[16];
    int n;
    c_arr_lane(&l), n = npts(&l);
    if (c_arr_row() < FD_NT) snprintf(r, sizeof r, "track %d", c_arr_row() + 1);
    else snprintf(r, sizeof r, "%s", c_arr_row() == FD_NT + 2 ? "master" : c_arr_row() == FD_NT ? "return A" : "return B");
    if (n) snprintf(out, (size_t)cap, "%s, %s, %d point%s", l.say, r, n, n == 1 ? "" : "s");
    else snprintf(out, (size_t)cap, "%s, %s, no points", l.say, r);
}
static void value_text(const arr_lane *l, float v, char *num, int ncap, char *sp, int scap)     /* "-9.5 DB"; "minus 9.5 decibels" */
{
    char a[16], u[8], s[64];
    const char *c;
    if (!l->p) {
        snprintf(num, (size_t)ncap, "%s", v >= 0.5f ? "MUTED" : "UNMUTED"), snprintf(sp, (size_t)scap, "%s", v >= 0.5f ? "muted" : "unmuted");
        return;
    }
    par_text(l->p, v, a, u, s);
    snprintf(num, (size_t)ncap, "%s%s%s", a, u[0] ? " " : "", u);
    c = strstr(s, ": ");
    c = c ? c + 2 : s;
    if (*c == '-') snprintf(sp, (size_t)scap, "minus %s", c + 1);
    else snprintf(sp, (size_t)scap, "%s", c);
}
static void card(const char *name, int pic, const char *value)
{
    snprintf(C.arr_card[0], sizeof C.arr_card[0], "%s", name);
    snprintf(C.arr_card[1], sizeof C.arr_card[1], "%s", value);
    C.arr_card[2][0] = (char)pic;
    C.pop = POP_ARR, C.pop_until = C.now + 1000u;
}
static void point_told(const arr_lane *l, int at, float v, int show)
{
    char num[16], sp[48], w[40];
    value_text(l, v, num, sizeof num, sp, sizeof sp), arr_place_say(at, w, sizeof w);
    if (show) card(l->name, AC_LANE, num);
    say("%s, %s, %s", l->say, w, sp);
}

/* ------------------------------------------------------------------ changes: a hold is one step of undo */
static int lcmd(int op, int a, int b, int d, float v, int pad, const void *blob, int nblob)
{
    fd_cmd k;
    memset(&k, 0, sizeof k);
    k.op = (uint16_t)op, k.flags = (uint16_t)(C.ln_did ? FD_CF_CONT : 0), k.t = (int16_t)hrow(), k.c = -1, k.dv = -1, k.pad = (int16_t)pad, k.a = a, k.b = b, k.d = d, k.v = v;
    if (!fd_ctl_cmd(&k, blob, nblob, &R)) {
        refused();
        return 0;
    }
    C.ln_did = 1;
    return 1;
}
static int put(const arr_lane *l, int at, float v) { return lcmd(FC_ARR_LANE, 0, l->inst ? 0 : l->param, at, v, l->inst ? l->lane : -1, 0, 0); }
static int g_put_at = -1;                                       /* the place the hold's point is at */
static void ramp_begin(int a, int d, float v0, float v1)
{
    C.rp_on = 1, C.rp_a = a, C.rp_d = d, C.rp_v0 = v0, C.rp_v1 = v1, C.rp_bend = 0;
}
static int ramp_send(void)
{
    arr_lane l;
    c_arr_lane(&l);
    if (l.lane < 0 && !put(&l, C.rp_a, C.rp_v0))                /* (its first point makes the mixer's lane) */
        return 0;
    c_arr_lane(&l);
    return l.lane >= 0 && lcmd(FC_ARR_RAMP, C.rp_a, C.rp_bend, C.rp_d, C.rp_v1, l.lane, &C.rp_v0, 4);
}
static void ramp_said(void)
{
    char b[40], a[40], d[40];
    b[0] = 0;
    if (C.rp_bend) snprintf(b, sizeof b, ", bend %s %d", C.rp_bend > 0 ? "plus" : "minus", abs(C.rp_bend));
    if (!P.tsec && C.rp_a % 16 == 0 && C.rp_d % 16 == 0)
        say("Ramp, bars %d to %d%s", C.rp_a / 16 + 1, C.rp_d / 16 + 1, b);
    else
        arr_place_say(C.rp_a, a, sizeof a), arr_place_say(C.rp_d, d, sizeof d), say("Ramp, from %s to %s%s", a, d, b);
}

/* ------------------------------------------------------------------ in and out, the wheel */
void arrl_open(void)
{
    C.ln_on = 1, C.ln_sel = 0, C.ln_hs = C.ln_hp = -1, C.rp_on = 0, C.ln_did = 0;
    say_view();
}
int arrl_back(void)
{
    if (!C.ln_on)
        return 0;
    C.ln_on = 0, C.ln_hs = C.ln_hp = -1, C.rp_on = 0;
    if (C.pop == POP_ARR) C.pop = POP_NONE;
    say_view();
    return 1;
}
void arrl_wheel(int d)
{
    arr_lane l;
    const int n = c_arr_lane(&l), was = C.ln_sel;
    if (C.ln_hs >= 0 || C.ln_hp >= 0)                           /* (one hold is one lane's) */
        return;
    C.ln_sel = clampi(C.ln_sel + d, 0, n - 1);
    if (C.ln_sel != was)
        say_view();
}
int arrl_press(void)                                            /* the wheel's press: Delete held, the lane's points taken out. 1: taken */
{
    arr_lane l;
    if (!C.ln_on)
        return 0;
    if (C.del.down) {
        C.del.used = 1, C.ln_did = 0;
        c_arr_lane(&l);
        if (!npts(&l)) say("No points to clear");
        else if (lcmd(FC_ARR_LANE, 2, l.inst ? 0 : l.param, 0, 0, l.lane, 0, 0))
            toast(l.name, "CLEARED"), say("%s cleared", l.say);
        C.ln_did = 0;
    }
    return 1;
}

/* ------------------------------------------------------------------ the steps */
static int s16(int i) { return (C.arr_at + i * c_arr_step()) / 4; }
static void points_out(const arr_lane *l, int from, int to)
{
    char w[40];
    C.del.used = 1, C.ln_did = 0;
    arr_place_say(from, w, sizeof w);
    if (l->lane < 0 || !lcmd(FC_ARR_SPAN, from, 0, to, 0, l->lane, 0, 0) || R.result < 1) say("No point there, %s", w);
    else say("Point taken out, %s", w);
    C.ln_did = 0;
}
static void ramp_none(void) { say("Both ends are in one sixteenth: no room for a ramp"); }      /* (the finest zooms: 668) */
int arrl_step(int i)                                            /* 1: the lane took it; 0: the ruler's (a click is the playhead) */
{
    arr_lane l;
    const int p = s16(i), e = s16(i + 1) > p ? s16(i + 1) : p + 1;
    c_arr_lane(&l);
    if (C.del.down) {                                           /* Delete held + a step: its points out */
        points_out(&l, p, e);
        return 1;
    }
    if (C.ln_hs >= 0 && C.step[C.ln_hs].down && C.ln_hs != i) { /* one held and another: a ramp from the earlier to the later */
        const int q = s16(C.ln_hs), a = q < p ? q : p, d = q < p ? p : q;
        C.step[C.ln_hs].used = 1;
        if (d > a) {
            ramp_begin(a, d, at_of(&l, a), at_of(&l, d));
            if (ramp_send())
                ramp_said();
            else
                C.rp_on = 0;
        } else
            ramp_none();
        return 1;
    }
    C.ln_hs = i, C.ln_did = 0, C.rp_on = 0, g_put_at = -1;
    return 0;
}
void arrl_step_up(int i)
{
    if (C.ln_hs == i)
        C.ln_hs = -1, C.rp_on = 0, C.ln_did = 0;
}

/* ------------------------------------------------------------------ the pads: a column is a pad's time, a row a quarter of the range */
static int g_pad_at;
void arrl_pad(int pad, int vel)
{
    arr_lane l;
    const int a = (C.arr_at + pad % 8 * 2 * c_arr_step()) / 4;
    float v;
    c_arr_lane(&l);
    v = kept(&l, ((float)(pad / 8) + (float)clampi(vel, 1, 127) / 127.0f) / 4.0f);     /* (the bottom row low, the top high: decided 17) */
    if (C.del.down) {                                           /* Delete held + a pad: that column's points out, as a step's */
        points_out(&l, a, a + (c_arr_step() / 2 > 0 ? c_arr_step() / 2 : 1));      /* (said as a step's: 667) */
        return;
    }
    if (C.ln_hp >= 0 && C.ln_hp % 8 != pad % 8 && a == g_pad_at) {
        ramp_none();
        return;
    }
    if (C.ln_hp >= 0 && C.ln_hp != pad && a != g_pad_at) {      /* one held and another: a ramp between them */
        const float v0 = at_of(&l, g_pad_at);
        if (g_pad_at < a) ramp_begin(g_pad_at, a, v0, v);
        else ramp_begin(a, g_pad_at, v, v0);
        if (ramp_send())
            ramp_said();
        else
            C.rp_on = 0;
        return;
    }
    C.ln_hp = pad, g_pad_at = a, C.ln_did = 0, C.rp_on = 0;
    if (put(&l, a, v))
        point_told(&l, a, v, 0);
}
void arrl_pad_up(int pad)
{
    if (C.ln_hp == pad)
        C.ln_hp = -1, C.rp_on = 0, C.ln_did = 0;
}

/* ------------------------------------------------------------------ the knobs: 1 the value (a held step's point, a ramp's end; with nothing held the value itself, recorded
 * while Record is on: KNOBS on LANES), 2 a ramp's BEND; the others have no job */
static int lane_dv(const arr_lane *l)                           /* the device a lane's value is on, as the knobs name it; -1 none */
{
    fd_inst in;
    const int h = hrow();
    if (!l->inst)
        return l->param == MX_LMUTE ? -1 : h < FD_NT ? DV_MIX : DV_SMIX0 + h - FD_NT;
    return r_find(&P, h < FD_NT ? h : -1, l->inst, &in) && (in.role == RL_SRC || in.role == RL_INS) ? r_dv(&in) : -1;
}
static void bend_card(void)
{
    char v[8];
    snprintf(v, sizeof v, C.rp_bend ? "%+d" : "0", C.rp_bend);
    card("BEND", AC_BEND, v);
}
void arrl_knob_touch(int i, int on)
{
    arr_lane l;
    c_arr_lane(&l);
    if (!on)
        return;
    if (i == 1 && C.rp_on)
        bend_card();
    else if (i == 0 && C.rp_on)
        point_told(&l, C.rp_d, C.rp_v1, 1);
    else if (i == 0 && C.ln_hs >= 0)
        point_told(&l, s16(C.ln_hs), at_of(&l, s16(C.ln_hs)), 1);
    else if (i == 0) {
        char num[16], sp[48];
        const int dv = lane_dv(&l);
        value_text(&l, now_of(&l), num, sizeof num, sp, sizeof sp);
        card(l.name, AC_LANE, num);
        say("%s, %s", l.say, sp);
        if (Q.rec && P.rlanes && dv >= 0) {                     /* held for the lanes, Touch (518), as any knob is; its let go is rec_hand_off's */
            const int tt = c_arr_row() < FD_NT ? c_arr_row() : C.trk;
            cmdq(FC_LANE_TOUCH, tt, -1, dv, 1, l.param, 0, 0, 0, 0);
            C.held[0].on = 1, C.held[0].t = (int16_t)tt, C.held[0].dv = (uint8_t)dv, C.held[0].id = (int16_t)l.param, C.held[0].in = 0;
        }
    } else if (C.pop == POP_ARR)
        C.pop = POP_NONE;
}
static float turned(const arr_lane *l, float v, int d)          /* as a knob turns that value anywhere: a continuous one by halves of a percent, Shift tenths of that */
{
    const int fine = c_shift();
    int n, div;
    if (l->p && l->p->kind == K_CONT)
        return clampf(v + (float)d * (fine ? 0.0005f : 0.005f), 0, 1);
    div = l->p && l->p->kind == K_INT ? (l->p->max - l->p->min > 16 ? (fine ? 4 : 1) : 4) : 6;
    C.acc[0] += d, n = C.acc[0] / div, C.acc[0] -= n * div;
    return l->p ? clampf(v + (float)n, l->p->min, l->p->max) : clampf(v + (float)n, 0, 1);
}
void arrl_knob(int i, int d)
{
    arr_lane l;
    float v;
    c_arr_lane(&l);
    if (i == 1 && C.rp_on) {                                    /* BEND: -100 rises late, 0 straight, +100 rises early */
        const int b = clampi(C.rp_bend + d, -100, 100);
        if (b != C.rp_bend) {
            C.rp_bend = b;
            ramp_send();
        }
        bend_card(), ramp_said();
        return;
    }
    if (i)
        return;
    if (C.rp_on) {
        v = turned(&l, C.rp_v1, d);
        if (v != C.rp_v1)
            C.rp_v1 = v, ramp_send();
        point_told(&l, C.rp_d, v, 1);
        return;
    }
    if (C.ln_hs >= 0) {                                         /* a step held: a point there, the gesture that locks a value on a step in a clip */
        const int p = s16(C.ln_hs);
        const float was = at_of(&l, p);
        C.step[C.ln_hs].used = 1;
        v = turned(&l, was, d);
        if (v != was || g_put_at != p)
            put(&l, p, v), g_put_at = p;
        point_told(&l, p, v, 1);
        return;
    }
    {
        const int dv = lane_dv(&l), h = hrow();
        char num[16], sp[48];
        v = turned(&l, now_of(&l), d);
        if (dv >= 0) param(h < FD_NT ? h : C.trk, dv, l.param, v, h < FD_NT ? -1 : -2);
        else if (!l.inst && v != now_of(&l)) {
            if (h < FD_NT) cmd(FC_TRACK_MUTE, h, -1, v >= 0.5f, 0, 0, 0);
            else cmd(FC_STRIP_FX, -1, -1, h - FD_NT, 4, 0, v >= 0.5f ? 1.0f : 0.0f);
        }
        value_text(&l, now_of(&l), num, sizeof num, sp, sizeof sp);
        card(l.name, AC_LANE, num);
        say("%s", sp);
    }
}
