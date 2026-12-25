/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* The control layer (core/ctl_core.c), its part: BEND, the page of a note's shape (docs/M0-AUDIT.md 809; the reference is
 * docs/mockups/note-bends/move.js, drawn and said as it has it). A step held and the wheel pressed twice, or SEQ's second page.
 * With a step held the eight knobs are the values of its notes, or of the one its pad chose; with none held, of the track's
 * notes to come, and the screen shows the chord that plays. Its knobs are no device's values: c_page has none for them while
 * it is in front, so nothing that works on a value (a lock, a lane, a mapping) takes them up.
 * What the parts share is in core/ctl_int.h */
#include "ctl_int.h"
#include "gfx.h"

enum { NK_SEMI, NK_PART, NK_BOOL, NK_BI, NK_PCT };
static const struct { const char *name, *said; int kind; } KN[NB_N] = {      /* the way they lie is the way the line runs, from its start to its end */
    { "START", "Start", NK_SEMI }, { "IN", "In", NK_PART }, { "OUT", "Out", NK_PART }, { "END", "End", NK_SEMI },
    { "TO NEXT", "To the next chord", NK_BOOL }, { "CURVE", "Curve", NK_BI }, { "PRESS START", "Pressure at the start", NK_PCT }, { "PRESS END", "Pressure at the end", NK_PCT } };
static int rnd(double x) { return (int)floor(x + 0.5); }        /* (as the mock-up rounds: halves up, under nothing too) */

/* ------------------------------------------------------------------ where it is in front, and what it is about */
int c_nb_has(int t) { return t < FD_NT && m_shape_has(&P.t[t]) != SHH_NONE; }      /* the track's notes bend, or are pressed at least */
int c_nb(void)
{
    const int t = C.trk;
    if (C.mode != MODE_NOTE || (C.ov && !c_pl_pinned()) || C.mixer || C.tset || C.sampling || C.grab || C.pads_view || c_lo() >= FD_NT || c_loop_mode() || !c_nb_has(t) || (C.mapv && !c_held_steps(0)))
        return 0;
    return C.trig_view == 2 || (!C.trig_view && C.indev[t] && C.dev[t] == DV_SEQ && c_nb_page(c_dev_at(t, DV_SEQ), C.page[t][DV_SEQ]));
}
static int held(int hs[16]) { return c_tumbling(C.trk) ? 0 : c_held_steps(hs); }     /* (under TUMBLE no step has a job: BEND there is the shape of its strikes) */
static int held_now(int hs[16])                         /* the steps held, past the hold window: nothing is shown before it ends */
{
    int all[16], n = held(all), i, k = 0;
    for (i = 0; i < n; i++)
        if (C.step[all[i] % 16].held)
            hs[k++] = all[i];
    return k;
}
/* the note a pad chose on the first step held, by its pitch; -1: all of them. One no longer there is chosen no more */
static int chosen(const fd_clip *c, int st)
{
    int idx[FD_CHORD], n, i;
    if (!C.nb_sel)
        return -1;
    for (n = m_step_notes(c, st, idx), i = 0; i < n; i++)
        if (c->n[idx[i]].pitch == C.nb_sel - 1)
            return C.nb_sel - 1;
    C.nb_sel = 0;
    return -1;
}
void nb_all(void) { C.nb_sel = 0; }
/* what the knobs are about: the chosen notes of the steps held, the first step's lowest first, each a step, a pitch and its
 * values; no step held: the track's shape for new notes, step -1. How many */
/* the shape the notes to come have. TUMBLE's strikes have no next chord: with TO NEXT on for the notes under STEP, a strike's END is 0 (glide.c, shape_now) */
static fd_shape to_come(void)
{
    fd_shape s = T()->defshape;
    if (s.n && c_tumbling(C.trk))
        s.n = 0, s.b = 0;
    return s;
}
typedef struct { int step, pitch, at; float v[NB_N]; } nb_it;     /* at: its place in the clip's notes */
static int items(nb_it o[16 * FD_CHORD])
{
    const fd_clip *c = c_clip();
    int hs[16], idx[FD_CHORD], i, j, k = 0, n;
    const int nh = held_now(hs), sel = nh ? chosen(c, hs[0]) : -1;
    if (!nh) {
        o[0].step = -1, o[0].pitch = 60, o[0].at = -1;
        const fd_shape d = to_come();
        m_sh_read(&d, o[0].v);
        return 1;
    }
    for (i = 0; i < nh; i++)
        for (n = m_step_chord(c, hs[i], idx), j = 0; j < n; j++)
            if (sel < 0 || c->n[idx[j]].pitch == sel) {
                o[k].step = hs[i], o[k].pitch = c->n[idx[j]].pitch, o[k].at = idx[j];
                m_shape(&c->n[idx[j]], o[k++].v);
            }
    return k;
}
static int goes_to(const fd_clip *c, int st, int pitch)  /* the pitch a note of that step glides to, -1 none */
{
    fd_pair pr[FD_CHORD];
    int n = m_pairs(c, st, pr, 0, 0);
    while (n-- > 0)
        if (pr[n].from == pitch)
            return pr[n].to;
    return -1;
}
/* why TO NEXT strikes the next chord in place of carrying on (NX_CARRY: it carries on): the reason of the first note the knobs are
 * about that has it on and strikes; for the notes to come, the track's */
static int strikes(const nb_it *l, int n)
{
    int i, w = NX_CARRY;
    for (i = 0; i < n && w == NX_CARRY; i++)
        if (l[i].v[NB_NEXT] > 0.5f)
            w = l[i].at < 0 ? m_next_why(T()) : m_note_why(T(), c_clip(), l[i].at);
    return w;
}
static int no_bend(int d) { return d <= NB_CURVE && m_shape_has(T()) == SHH_PRESS; }       /* BAD RECEPTION and what else takes pressure alone: the first six do nothing */
static int no_next(int d) { return d == NB_NEXT && c_tumbling(C.trk); }
static int unheard(int d, const nb_it *l, int n)        /* a pressure is set, and nothing hears it */
{
    int i, any = 0;
    for (i = 0; i < n; i++)
        any |= l[i].v[d] > 0;
    return (d == NB_PRESS0 || d == NB_PRESS1) && any && m_press_heard(T()) == PH_NOT_MAPPED;
}

/* under a pressure's number: what it moves, where that is by a mapping, so that the first one's is seen and not only said (810) */
static const char *press_to(int d, const nb_it *l, int n, char o[16])
{
    const fd_map *m = d == NB_PRESS0 || d == NB_PRESS1 ? m_press_map(T()) : 0;
    const fd_param *p;
    if (unheard(d, l, n))
        return "NOT MAPPED";
    if (!m || m_press_heard(T()) != PH_MAPPED)
        return "";
    p = m->inst == T()->id_src ? dev_param(c_dev_at(C.trk, DV_SOUND), m->param) : 0;
    snprintf(o, 16, "TO %.10s", p ? p->label : "A VALUE");
    return o;
}

/* ------------------------------------------------------------------ a value in letters and in words */
static const char *tenths(float v, char o[12])
{
    const int a = abs(rnd((double)v * 10));
    if (a % 10) snprintf(o, 12, "%d.%d", a / 10, a % 10);
    else snprintf(o, 12, "%d", a / 10);
    return o;
}
static const char *vtxt(int d, float v, char o[16])
{
    char b[12];
    switch (KN[d].kind) {
    case NK_SEMI: snprintf(o, 16, "%s%s", v > 0 ? "+" : v < 0 ? "-" : "", tenths(v, b)); break;
    case NK_BOOL: snprintf(o, 16, v > 0.5f ? "ON" : "OFF"); break;
    case NK_BI: snprintf(o, 16, "%s%d", v > 0 ? "+" : "", rnd((double)v)); break;
    default: snprintf(o, 16, "%d%%", rnd((double)v)); break;
    }
    return o;
}
static const char *unit(int d, float v)
{
    switch (KN[d].kind) {
    case NK_SEMI: return abs(rnd((double)v * 10)) == 10 ? "SEMITONE" : "SEMITONES";
    case NK_PART: return "OF THE NOTE";
    case NK_BI: return rnd((double)v) == 0 ? "STRAIGHT" : v > 0 ? "FAST FIRST" : "SLOW FIRST";
    default: return "";
    }
}
static const char *words(int d, float v, char *o, int cap)
{
    char b[12];
    switch (KN[d].kind) {
    case NK_SEMI:
        if (rnd((double)v * 10) == 0) snprintf(o, (size_t)cap, "on the note's pitch");
        else snprintf(o, (size_t)cap, "%s %s %s", tenths(v, b), abs(rnd((double)v * 10)) == 10 ? "semitone" : "semitones", v > 0 ? "above" : "below");
        break;
    case NK_BOOL: snprintf(o, (size_t)cap, v > 0.5f ? "on" : "off"); break;
    case NK_BI:
        if (rnd((double)v) == 0) snprintf(o, (size_t)cap, "straight");
        else snprintf(o, (size_t)cap, "%d%%, %s", abs(rnd((double)v)), v > 0 ? "fast first" : "slow first");
        break;
    default: snprintf(o, (size_t)cap, "%d%%%s", rnd((double)v), KN[d].kind == NK_PART ? " of the note" : ""); break;
    }
    return o;
}
static int same(int d, const nb_it *l, int n)           /* one value for all of them, as it is written */
{
    char a[16], b[16];
    int i;
    for (vtxt(d, l[0].v[d], a), i = 1; i < n; i++)
        if (strcmp(a, vtxt(d, l[i].v[d], b)))
            return 0;
    return 1;
}
static int alike(int d, const nb_it *l, int n)          /* .. what the card and the words go by. END's value is the next chord too where TO NEXT is on, so there that counts as well */
{
    return same(d, l, n) && (d != NB_END || same(NB_NEXT, l, n));
}
static const char *who(int st, char *o, int cap)        /* "all 3 notes", "G4", "no notes" */
{
    const fd_clip *c = c_clip();
    int idx[FD_CHORD];
    const int n = m_step_chord(c, st, idx), sel = chosen(c, st);
    if (!n) snprintf(o, (size_t)cap, "no notes");
    else if (sel >= 0 || n == 1) c_note_name(C.trk, sel >= 0 ? sel : c->n[idx[0]].pitch, 1, o, cap);
    else snprintf(o, (size_t)cap, "all %d notes", n);
    return o;
}
int c_nb_words(char *out, int cap)                      /* the page in words; 0: another view's, or SEQ's own say it */
{
    int hs[16];
    char w[32];
    if (!c_nb())
        return 0;
    if (held(hs)) snprintf(out, (size_t)cap, "Step %d, %s", hs[0] % 16 + 1, who(hs[0], w, sizeof w));
    else if (C.trig_view) snprintf(out, (size_t)cap, "Track %d, %s, bend page", C.trk + 1, T()->name);
    else return 0;
    return 1;
}
static void no_notes(void)                              /* (once, not at each click of a knob that goes on turning) */
{
    if (C.now >= C.toast_until || strcmp(C.toast[0], "NO NOTES"))
        say("No notes on this step");
    toast("NO NOTES", "HERE");
}
static void card_say(int d)
{
    nb_it l[16 * FD_CHORD];
    const int n = items(l), w = d == NB_NEXT && n ? strikes(l, n) : NX_CARRY;
    char v[48], more[64] = "";
    if (!n) {
        say("No notes on this step");
        return;
    }
    if (no_next(d)) {
        say("%s: off. Tumble has no next chord", KN[d].said);
        return;
    }
    if (no_bend(d)) snprintf(more, sizeof more, ". This instrument does not bend");
    else if (w != NX_CARRY) snprintf(more, sizeof more, ". Strikes the next chord: %s", FD_NX_SAY[w]);
    else if (unheard(d, l, n)) snprintf(more, sizeof more, ". Nothing is mapped to pressure");
    say("%s: %s%s%s", KN[d].said, d == NB_END && l[0].v[NB_NEXT] > 0.5f ? "the next chord" : alike(d, l, n) ? words(d, l[0].v[d], v, sizeof v) : "the notes differ",
        l[0].step < 0 ? ", for new notes" : "", more);
}

/* ------------------------------------------------------------------ the hands */
void nb_open(void)                                      /* the wheel's second press with a step held */
{
    int hs[16];
    char w[32];
    C.trig_view = 2, C.nb_sel = 0, C.pop = POP_NONE;
    if (held(hs))
        say("Bend page, %s", who(hs[0], w, sizeof w));
}
static void card_up(int d) { C.pop = POP_ENC, C.pop_enc = d, C.pop_until = C.now + 1000u; }
/* value d of one of them set. 0: refused, and said */
static int put(const nb_it *q, int d, float v, int *moved)
{
    if (q->step < 0) {
        if (!cmd(FC_SHAPE_DEF, C.trk, -1, 0, 0, d, v))
            return 0;
    } else {
        keep_once(d == NB_PRESS0 || d == NB_PRESS1 ? "PRESSURE" : "BEND");
        if (!clip(FC_NOTE_SHAPE, q->step, q->pitch, d, v))
            return 0;
    }
    if (R.result > 0)
        *moved = R.result;
    return 1;
}
static void set_all(int d, int clicks, int plain)       /* each by as much, or each back to a plain note's */
{
    nb_it l[16 * FD_CHORD];
    const int n = items(l);
    int i, moved = 0;
    for (i = 0; i < n && !no_bend(d) && !no_next(d); i++) {
        const float was = l[i].v[d];
        const int next = d == NB_END && l[i].v[NB_NEXT] > 0.5f;
        double v = next ? 0 : (double)was;
        if (plain) v = (double)M_SHAPE_PLAIN[d];
        else if (KN[d].kind == NK_SEMI) v = c_shift() ? rnd(v * 10 + clicks) / 10.0 : rnd(v) + clicks;     /* a semitone a click, with Shift a tenth */
        else if (KN[d].kind == NK_BOOL) v = clicks > 0;
        else v += clicks * (d == NB_CURVE ? 10 : 5);
        v = v < (double)M_SHAPE_LO[d] ? (double)M_SHAPE_LO[d] : v > (double)M_SHAPE_HI[d] ? (double)M_SHAPE_HI[d] : v;
        if (((float)v != was || next) && !put(&l[i], d, (float)v, &moved))
            return;
    }
    card_say(d);
    if (moved) {                                        /* the first pressure on an instrument that hears none: what it moves now */
        const fd_param *p = dev_param(c_dev_at(C.trk, DV_SOUND), moved - 1);
        if (p)
            say("Pressure now moves %s", p->name);
    }
}
/* a finger on a knob: its card; with Delete, its value back to a plain note's. One touch is one step of undo, with a step held too:
 * what was changed before it is a step of its own, and what is changed once the knob is let go */
void nb_touch(int d, int on)
{
    nb_it l[16 * FD_CHORD];
    C.edit_open = 0;
    if (!on)
        return;
    if (held(0))
        use_held();                                     /* (another control joins in: the step counts as held at once) */
    if (!items(l)) {
        C.pop = POP_NONE;
        say("No notes on this step");
        return;
    }
    card_up(d);
    if (C.del.down)
        C.del.used = 1, set_all(d, 0, 1);
    else
        card_say(d);
}
void nb_turn(int d, int clicks)
{
    nb_it l[16 * FD_CHORD];
    if (held(0))
        use_held();
    if (!items(l)) {
        no_notes();
        return;
    }
    card_up(d), C.pop_turn_until = C.now + 900u;
    if (KN[d].kind == NK_BOOL && !C.del.down)           /* a switch: six clicks, as every other on the Move */
        C.acc[d] += clicks, clicks = C.acc[d] / 6, C.acc[d] -= clicks * 6;
    if (C.del.down)                                     /* (the hand that touched it with Delete held turns it a little too) */
        C.del.used = 1, set_all(d, 0, 1);
    else if (clicks)
        set_all(d, clicks, 0);
}
int nb_pad(int st, int pitch)                           /* a step held, a pad of one of its notes: that note alone, and again: all of them. 0: no note of the step's */
{
    const fd_clip *c = c_clip();
    int idx[FD_CHORD], i;
    const int n = m_step_notes(c, st, idx);
    char nm[24];
    for (i = 0; i < n && c->n[idx[i]].pitch != pitch; i++)
        ;
    if (i == n)
        return 0;
    C.nb_sel = n == 1 || chosen(c, st) == pitch ? 0 : pitch + 1, C.pop = POP_NONE;
    if (C.nb_sel || n == 1) say("Only %s", c_note_name(C.trk, pitch, 1, nm, sizeof nm));
    else say("All %d notes", n);
    return 1;
}
/* An undo or redo, whoever asked for it, that changed the pitches of the steps held: the one chosen may be another note's
 * now, so all are chosen again. Looked at before each thing pressed or turned, and once a tick */
void nb_look(void)
{
    static unsigned turns;
    static uint8_t was[16][16];                         /* a bit a pitch, of each step held, as at the last look */
    uint8_t is[16][16];
    const int turned = turns != u_turns;
    const fd_clip *c;
    int hs[16], idx[FD_CHORD], i, j, n;
    turns = u_turns;
    if (!C.nb_sel)
        return;
    c = c_clip(), memset(is, 0, sizeof is);
    for (i = held_now(hs); i-- > 0;)
        for (n = m_step_notes(c, hs[i], idx), j = 0; j < n; j++)
            is[i][c->n[idx[j]].pitch >> 3 & 15] |= (uint8_t)(1 << (c->n[idx[j]].pitch & 7));
    if (turned && memcmp(is, was, sizeof is)) {
        nb_all();
        if (held_now(hs) && (n = m_step_notes(c, hs[0], 0)) > 1)
            say("All %d notes", n);
    }
    memcpy(was, is, sizeof was);
}
void nb_added(int st, int pitch)                        /* .. and a dark pad: its note put in, said */
{
    const fd_clip *c = c_clip();
    int idx[FD_CHORD], n = m_step_notes(c, st, idx);
    char nm[24];
    while (n-- > 0)
        if (c->n[idx[n]].pitch == pitch)
            say("%s on", c_note_name(C.trk, pitch, 1, nm, sizeof nm));
}

/* ------------------------------------------------------------------ the chord that plays */
/* The step whose notes sound, and how many steps ago it began (under nothing: nothing plays). Followed as it goes, so it
 * holds whichever way the clip runs; where it was not seen to begin, the last step with notes behind the playhead */
static struct { int t, c, s; int64_t t0; } L = { -1, -1, -1, 0 };
static const fd_clip *live(int *step, double *ago)
{
    const int t = C.trk, now = Q.playing ? q_step(t) : -1, ci = now >= 0 ? Q.tr[t].clip : c_lo_sel(t);
    const fd_clip *c = &P.t[t].clip[ci % FD_NCA];
    const int a = m_clip_start(c), n = c->len > 0 ? c->len : 1, by = c->dir == DIR_REV ? -1 : 1, one = q_step_ticks(c, now < 0 ? a : now);
    const int64_t began = Q.tr[t].next - one;
    int k, went = 0, s = now >= 0 ? now : a;
    const int goes_on = now >= 0 && L.t == t && L.c == ci && L.s >= 0 && L.s != now && m_step_notes(c, L.s, 0) && !m_step_notes(c, now, 0) && Q.tick >= L.t0;
    if (!goes_on) {
        for (k = 0; k < n && !m_step_notes(c, s, 0); k++) {
            s = a + ((s - a - by) % n + n) % n;
            went += !m_dead(c, s);
        }
        L.t = t, L.c = ci, L.s = s, L.t0 = began - (int64_t)went * one;
    }
    *step = L.s, *ago = now < 0 ? -1 : (double)(Q.tick - L.t0) / one;
    return c;
}
static double since(const fd_clip *c, int st)           /* .. how long ago that step of that clip began, in steps; under nothing: it is not the one that plays */
{
    const int t = C.trk, now = Q.playing ? q_step(t) : -1;
    int s;
    double ago;
    if (live(&s, &ago) != c || ago < 0)
        return -1;
    if (s != st && (c->dir == DIR_FWD || c->dir == DIR_REV)) {      /* (an earlier step's long notes) */
        const int n = c->len > 0 ? c->len : 1;
        s = c->dir == DIR_REV ? st - now : now - st;
        return (s % n + n) % n + (double)(Q.tick - Q.tr[t].next) / q_step_ticks(c, now) + 1;
    }
    return s == st ? ago : -1;
}

/* ------------------------------------------------------------------ the screen */
static void dots_v(gfx *s, int x, int y, int h, int by)
{
    int i;
    for (i = 0; i < h; i += by)
        g_set(s, x, y + i, 1);
}
typedef struct { double lo, hi; int y0, h; } nb_scale;  /* pitches to dots */
static double at_y(const nb_scale *k, double p) { return k->y0 + k->h - 1 - (p - k->lo) / (k->hi - k->lo) * (k->h - 1); }
/* a note's line from u0 to u1 of its length, w dots for the whole: as thick as it is pressed, 2 dots to 5; not chosen: one dot */
static void line_of(gfx *s, const fd_note *n, float end, int x0, int w, const nb_scale *k, int thick, double u0, double u1)
{
    int x, y1 = 0, have = 0;
    for (x = rnd(u0 * (w - 1)); x <= rnd(u1 * (w - 1)); x++) {
        const float u = w > 1 ? (float)x / (float)(w - 1) : 0;
        const int y = rnd(at_y(k, n->pitch + (double)m_shape_bend(n, u, end, 0))), a = have && y1 < y ? y1 : y, b = have && y1 > y ? y1 : y;
        const int t = thick ? 2 + rnd(3 * (double)m_shape_press(n, u)) : 1;
        g_vl(s, x0 + x, a - ((t - 1) >> 1), b - a + t, 1);
        y1 = y, have = 1;
    }
}
static float end_of(const fd_clip *c, int st, fd_note *n)          /* the way to its end; on an instrument that does not bend its line is made level */
{
    float v[NB_N];
    int to;
    if (m_shape_has(T()) == SHH_PRESS)
        n->sa = n->sb = 0, n->sn = 0;
    m_shape(n, v);
    if (v[NB_NEXT] < 0.5f)
        return v[NB_END];
    to = goes_to(c, st, n->pitch);
    return to < 0 ? 0 : (float)(to - n->pitch);
}
enum { X0 = 4, W0 = 112, Y0 = 19, H0 = 43 };           /* the picture's place */
/* the pitches it shows, lo to hi, with a little room and an octave and more at the least. The same thing drawn again (what) goes over to a new scale */
static nb_scale scale_to(const void *of, int what, double lo, double hi)
{
    static struct { const void *of; int what; uint32_t at; double lo, hi; } was;
    lo -= 1.5, hi += 1.5;
    if (hi - lo < 14) {
        const double d = (14 - hi + lo) / 2;
        lo -= d, hi += d;
    }
    if (was.of != of || was.what != what || C.now - was.at > 250u)
        was.of = of, was.what = what, was.lo = lo, was.hi = hi;
    else {
        const double e = 1 - pow(0.8, (C.now - was.at) / 16.7);     /* a fifth of the way in each sixtieth of a second */
        was.lo += (lo - was.lo) * e, was.hi += (hi - was.hi) * e;
    }
    was.at = C.now;
    return (nb_scale){ was.lo, was.hi, Y0, H0 };
}
/* TUMBLE's strikes: each one's line at its pitch over the strike's length, a dot where it is (q_shapes); none sounding, one line, the track's own shape */
static void strikes_draw(gfx *s)
{
    fd_shnow now[FD_NSEQCH];
    const fd_clip *c = c_clip();
    const fd_shape d = to_come();
    fd_note m;
    int n = q_shapes(C.trk, now), i, k = 0, q;
    float end;
    double lo = 1e9, hi = -1e9;
    nb_scale y;
    for (i = 0; i < n; i++)
        if (now[i].clip < 0)                            /* (a clip's note may still sound as TUMBLE is put on) */
            now[k++] = now[i];
    n = k;
    memset(&m, 0, sizeof m);
    m_shape_give(&m, &d), end = end_of(c, -1, &m);
    if (!n)
        now[0].now = 60, k = 1;
    for (i = 0; i < k; i++) {
        const double p = now[i].now, a = p + (m.sa < 0 ? m.sa : 0) / 10.0, b = p + (m.sa > 0 ? m.sa : 0) / 10.0;
        lo = a < lo ? a : lo, hi = b > hi ? b : hi;
        lo = p + (double)end < lo ? p + (double)end : lo, hi = p + (double)end > hi ? p + (double)end : hi;
    }
    y = scale_to(c, n ? -2 : -3, lo, hi);
    for (q = 0; q < 2; q++)
        for (i = 0; i < k; i++) {
            m.pitch = now[i].now;
            if (!q)
                g_dots(s, X0, rnd(at_y(&y, m.pitch)), W0, 4), line_of(s, &m, end, X0, W0, &y, 1, 0, 1);
            else if (n) {
                const int x = X0 + rnd((double)now[i].x * (W0 - 1)), v = rnd(at_y(&y, m.pitch + (double)now[i].bend));
                g_fill(s, x - 3, v - 3, 7, 7, 0), g_fill(s, x - 2, v - 2, 5, 5, 1);
            }
        }
}
/* a step's notes over the time to the next chord, at their pitches; the next chord's stand at the right edge. sel: the pitch
 * chosen, -1 all of them */
static void picture(gfx *s, const fd_clip *c, int st, int sel)
{
    enum { W = W0, H = H0 };
    int ia[FD_CHORD], ib[FD_CHORD], gap = 0, i, m, q, xe;
    const int n = m_step_chord(c, st, ia), s2 = m_next_chord(c, st, &gap), other = s2 >= 0 && s2 != st;
    fd_note nt[FD_CHORD];
    float end[FD_CHORD];
    double len[FD_CHORD], T0 = gap, lo = 1e9, hi = -1e9, ago;
    nb_scale k;
    if (!n)
        return;
    for (i = 0; i < n; i++) {
        double p;
        nt[i] = c->n[ia[i]], end[i] = end_of(c, st, &nt[i]);
        len[i] = nt[i].sn && gap > 0 ? gap : (double)nt[i].len / FD_SUB;
        T0 = len[i] > T0 ? len[i] : T0;
        for (q = 0; q < 3; q++) {
            p = nt[i].pitch + (q == 1 ? nt[i].sa / 10.0 : q == 2 ? (double)end[i] : 0);
            lo = p < lo ? p : lo, hi = p > hi ? p : hi;
        }
    }
    for (m = other ? m_step_chord(c, s2, ib) : 0, i = 0; i < m; i++)
        lo = c->n[ib[i]].pitch < lo ? c->n[ib[i]].pitch : lo, hi = c->n[ib[i]].pitch > hi ? c->n[ib[i]].pitch : hi;
    k = scale_to(c, st, lo, hi);
    xe = X0 + rnd(gap / T0 * W);
    if (other) {
        dots_v(s, xe, Y0, H, 3);
        for (i = 0; i < m; i++)
            g_fill(s, xe + 3, rnd(at_y(&k, c->n[ib[i]].pitch)) - 1, 8, 3, 1);
    }
    for (i = 0; i < n; i++)
        g_dots(s, X0, rnd(at_y(&k, nt[i].pitch)), rnd(len[i] / T0 * W) < W ? rnd(len[i] / T0 * W) : W, 4);
    for (q = 0; q < 2; q++)                             /* the chosen ones over the others */
        for (i = 0; i < n; i++)
            if ((sel < 0 || nt[i].pitch == sel) == q)
                line_of(s, &nt[i], end[i], X0, rnd(len[i] / T0 * W) < W ? rnd(len[i] / T0 * W) : W, &k, q, 0, 1);
    ago = since(c, st);
    {                                                   /* how far along: as the sound has it where one of them is shaped, else by the clock */
        fd_shnow now[FD_NSEQCH];
        const int nn = ago >= 0 ? q_shapes(C.trk, now) : 0;
        int j, on = 0;
        for (i = 0; i < n; i++)
            on |= ago >= 0 && ago < len[i];
        for (j = 0; j < nn; j++)
            for (i = 0; i < n; i++)
                if (now[j].clip == Q.tr[C.trk].clip && now[j].step == st && now[j].pitch == nt[i].pitch && nt[i].nrt == 0 && c->t[st].ratch < 2)
                    ago = (double)now[j].x * len[i], on = 1, j = nn, i = n;
        if (on) {
            const int x = X0 + rnd(ago / T0 * W);
            for (i = Y0; i < Y0 + H; i++)
                g_set(s, x, i, i & 1);
        }
    }
}
void c_nb_draw(gfx *s)
{
    const fd_clip *c = c_clip();
    int hs[16], idx[FD_CHORD], n;
    char b[24];
    if (!held_now(hs)) {                                /* no step held: what plays, live */
        int st;
        double ago;
        g_text(s, 2, 1, "BEND", 1, 2);
        if (c_tumbling(C.trk)) {
            strikes_draw(s);
            return;
        }
        c = live(&st, &ago);
        snprintf(b, sizeof b, "STEP %d", st + 1);
        g_text(s, 126 - g_textw(b, 1), 5, b, 1, 1);
        picture(s, c, st, -1);
        return;
    }
    n = m_step_chord(c, hs[0], idx);
    if (!n) snprintf(b, sizeof b, "EMPTY");
    else if (chosen(c, hs[0]) >= 0 || n == 1) c_note_name(C.trk, chosen(c, hs[0]) >= 0 ? chosen(c, hs[0]) : c->n[idx[0]].pitch, 0, b, sizeof b);
    else snprintf(b, sizeof b, "ALL %d", n);
    if (g_textw(b, 2) <= 74) g_text(s, 2, 1, b, 1, 2);
    else g_text(s, 2, 5, b, 1, 1);                      /* (BRACKISH's and BAD RECEPTION's notes have names, some too long to stand large beside the page's) */
    g_text(s, 126 - g_textw("BEND", 2), 1, "BEND", 1, 2);
    picture(s, c, hs[0], chosen(c, hs[0]));
}
/* a knob touched or turned: its name, its own picture and its value have the screen */
int c_nb_card(gfx *s)
{
    enum { X = 4, W = 54, BX = 70, BY = 40, BW = 56 };
    static nb_it l[16 * FD_CHORD];
    const fd_clip *c = c_clip();
    const int d = C.pop_enc, n = d >= 0 && d < NB_N ? items(l) : 0;
    char b[24], nm[16], to[16];
    const char *v, *u = "";
    float end, lo, hi, r;
    fd_note m;
    nb_scale k = { 0, 1, 16, 40 };
    int toN, one, i, w, off, x, y, press;
    double f;
    if (d < 0 || d >= NB_N)
        return 0;
    if (!n) {
        c_nb_draw(s);
        return 1;
    }
    off = no_bend(d) && !no_next(d), toN = d == NB_END && l[0].v[NB_NEXT] > 0.5f && !off;
    one = alike(d, l, n);
    g_fill(s, 0, 0, GW, 9, 1);
    g_tiny(s, 3, 2, KN[d].name, 0, 1);
    snprintf(b, sizeof b, "K%d", d + 1);
    g_tiny(s, 125 - g_tinyw(b, 1), 2, b, 0, 1);
    w = d == NB_NEXT && !off ? strikes(l, n) : NX_CARRY;
    if (off) v = "NO BEND";
    else if (toN) {
        const int key = n == 1 && l[0].step >= 0 ? goes_to(c, l[0].step, l[0].pitch) : -1;
        v = "NEXT", u = "CHORD";
        if (key >= 0)
            snprintf(b, sizeof b, "IS %s", c_note_name(C.trk, key, 0, nm, sizeof nm)), u = b;
    } else if (!one) v = "VARIES", u = w != NX_CARRY ? FD_NX_WORD[w] : press_to(d, l, n, to);      /* (what is said of one of them is shown too) */
    else if (w != NX_CARRY) v = "STRIKES", u = FD_NX_WORD[w];
    else v = vtxt(d, l[0].v[d], nm), u = no_next(d) ? "NO NEXT CHORD" : KN[d].kind == NK_PCT ? press_to(d, l, n, to) : unit(d, l[0].v[d]);
    g_tiny(s, 70, 17, v, 1, 2);
    if (u[0])
        g_tiny(s, 70, 30, u, 1, 1);
    if (KN[d].kind == NK_BOOL) {
        for (i = 0; i < 2; i++)
            if (!off && i == (l[0].v[NB_NEXT] > 0.5f)) g_fill(s, BX + i * 30, BY, 26, 9, 1);
            else g_rect(s, BX + i * 30, BY, 26, 9, 1);
    } else {
        const int mid = BX + BW / 2;
        f = off ? 0 : toN ? 1 : KN[d].kind == NK_SEMI ? (double)l[0].v[d] / 24 : (double)l[0].v[d] / 100;
        g_rect(s, BX, BY, BW, 9, 1);
        if (KN[d].kind == NK_SEMI || KN[d].kind == NK_BI) {
            w = rnd(f * (BW / 2 - 2));
            g_vl(s, mid, BY - 1, 11, 1);
            if (w > 0) g_fill(s, mid, BY + 2, w, 5, 1);
            else g_fill(s, mid + w, BY + 2, -w, 5, 1);
        } else
            g_fill(s, BX + 2, BY + 2, rnd(f * (BW - 4)), 5, 1);
    }
    /* the picture: the note's line, the part this knob makes thick, a dot running along it */
    memset(&m, 0, sizeof m);
    for (i = 0; i < NB_N; i++)
        if (i != NB_NEXT)
            m_shape_set(&m, i, l[0].v[i]);
    m.pitch = (uint8_t)l[0].pitch;
    if (l[0].step >= 0)
        m_shape_set(&m, NB_NEXT, l[0].v[NB_NEXT]);
    end = end_of(c, l[0].step, &m);
    {
        const float a = m.sa / 10.0f, in = l[0].v[NB_IN] / 100, out = l[0].v[NB_OUT] / 100;
        fd_note flat;
        lo = (a < end ? a : end) < 0 ? (a < end ? a : end) : 0, hi = (a > end ? a : end) > 0 ? (a > end ? a : end) : 0;
        lo -= 1, hi += 1, r = hi - lo > 6 ? hi - lo : 6;
        k.lo = m.pitch + (double)(lo + hi) / 2 - (double)r / 2, k.hi = m.pitch + (double)(lo + hi) / 2 + (double)r / 2;
        press = d == NB_PRESS0 || d == NB_PRESS1;
        g_dots(s, X, rnd(at_y(&k, m.pitch)), W, 3);
        line_of(s, &m, end, X, W, &k, press, 0, 1);
        flat = m, m_shape_set(&flat, NB_PRESS0, 40), m_shape_set(&flat, NB_PRESS1, 40);
        if (d == NB_START || d == NB_IN) line_of(s, &flat, end, X, W, &k, 1, 0, (double)in);
        else if (d == NB_OUT || d == NB_END || d == NB_NEXT) line_of(s, &flat, end, X, W, &k, 1, 1 - (double)out, 1);
        else if (d == NB_CURVE) line_of(s, &flat, end, X, W, &k, 1, 0, a != 0 ? (double)in : 0), line_of(s, &flat, end, X, W, &k, 1, end != 0 ? 1 - (double)out : 1, 1);
        if ((d == NB_IN && a == 0) || (d == NB_OUT && end == 0)) {      /* the part with nothing in it to see: a bracket under it */
            const int x0 = X + rnd(d == NB_IN ? 0 : (1 - (double)out) * W), x1 = X + rnd(d == NB_IN ? (double)in * W : W);
            g_hl(s, x0, 58, x1 - x0, 1), g_vl(s, x0, 56, 5, 1), g_vl(s, x1 - 1, 56, 5, 1);
        }
    }
    if ((d == NB_NEXT || toN) && m.sn)                  /* where it lands */
        g_fill(s, X + W + 1, rnd(at_y(&k, m.pitch + (double)end)) - 2, 5, 5, 1);
    f = (C.now % 1400u) / 1400.0;
    x = X + rnd(f * (W - 1)), y = rnd(at_y(&k, m.pitch + (double)m_shape_bend(&m, (float)f, end, 0)));
    g_fill(s, x - 3, y - 3, 7, 7, 0), g_fill(s, x - 2, y - 2, 5, 5, 1);
    return 1;
}

/* ------------------------------------------------------------------ the lights */
/* A pad. A step held: its notes white, or where one is chosen that one white and the others at three quarters of the track's
 * colour; the notes a chosen one glides to blue. None held: the notes of the chord that plays, green. 0: a pad of the layout's */
int c_nb_pad(int pad, int rgb[3])
{
    enum { ON = 1, PICKED = 2, TO = 4, PLAYS = 8 };
    static uint8_t what[128];
    static uint32_t at;
    static const uint8_t *q;
    static const uint8_t BLUE[3] = { 40, 110, 255 }, GREEN[3] = { 0, 224, 80 }, WHITE[3] = { 255, 255, 255 };
    const int pitch = c_nb() && !(pad % 8 == 0 && c_bend_col(C.trk)) ? c_pad_pitch(C.trk, pad) : -1;      /* (PAD BEND's column plays no notes: 793) */
    int i, by = 4;
    if (pitch < 0)
        return 0;
    if (at != C.now || !pad) {                          /* (worked out once a pass over the pads) */
        const fd_clip *c = c_clip();
        int hs[16], idx[FD_CHORD], n, st;
        double ago;
        memset(what, 0, sizeof what), at = C.now;
        if (held_now(hs)) {
            const int sel = chosen(c, hs[0]);
            for (n = m_step_chord(c, hs[0], idx), i = 0; i < n; i++) {
                const fd_note *e = &c->n[idx[i]];
                const int mine = sel < 0 || e->pitch == sel, to = mine && e->sn && m_shape_has(T()) == SHH_BOTH ? goes_to(c, hs[0], e->pitch) : -1;
                what[e->pitch & 127] |= ON | (mine ? PICKED : 0);
                if (to >= 0)
                    what[to & 127] |= TO;
            }
        } else if (c_tumbling(C.trk)) {
            fd_shnow now[FD_NSEQCH];
            for (n = q_shapes(C.trk, now), i = 0; i < n; i++)
                if (now[i].clip < 0)
                    what[now[i].now & 127] |= PLAYS;
        } else if ((c = live(&st, &ago)), ago >= 0) {
            int gap = 0;
            m_next_chord(c, st, &gap);
            for (n = m_step_chord(c, st, idx), i = 0; i < n; i++)
                if (ago < (c->n[idx[i]].sn && gap ? gap : (double)c->n[idx[i]].len / FD_SUB))
                    what[c->n[idx[i]].pitch & 127] |= PLAYS;
        }
    }
    i = what[pitch & 127];
    if (i & PICKED) q = WHITE;
    else if (i & ON) q = m_track_rgb(C.trk), by = 3;
    else if (i & TO) q = BLUE;
    else if ((i & PLAYS) && C.padpitch[pad] < 0) q = GREEN;
    else return 0;
    for (i = 0; i < 3; i++)
        rgb[i] = q[i] * by / 4;
    return 1;
}
/* .. and a pad of the layout's while a step is held: at half its light, so the notes stand out. v: its colour of the palette. 0: as it is */
int c_nb_dim(int v, int rgb[3])
{
    const uint8_t *q = m_track_rgb(C.trk);
    int hs[16], i;
    const int grey = v == C_LGREY ? 42 : v == C_GREY ? 30 : v == C_DGREY ? 21 : -1;
    if ((grey < 0 && v != m_track_col(C.trk)) || !c_nb() || !held_now(hs))
        return 0;
    for (i = 0; i < 3; i++)
        rgb[i] = grey >= 0 ? grey : rnd(q[i] * 0.21);
    return 1;
}
void c_nb_knob(int i, int rgb[3])                       /* a knob: the track's colour, as bright as the first note's value is far from nothing; no notes: dark */
{
    static nb_it l[16 * FD_CHORD];
    const uint8_t *q = m_track_rgb(C.trk);
    int c;
    double f = 0;
    rgb[0] = rgb[1] = rgb[2] = 0;
    if (i >= NB_N || no_next(i) || !items(l))
        return;
    if (!no_bend(i))
        f = i == NB_END && l[0].v[NB_NEXT] > 0.5f ? 1 : fabs((double)l[0].v[i]) / (KN[i].kind == NK_SEMI ? 24 : KN[i].kind == NK_BOOL ? 1 : 100);
    for (c = 0; c < 3; c++)
        rgb[c] = rnd(q[c] * (0.1 + 0.9 * (f > 1 ? 1 : f)));
}
