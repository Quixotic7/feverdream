/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* The control layer (core/ctl_core.c), its part: nothing that changes the timeline covers it (docs/mockups/arranger-move-tools/NOTES.md, M0-AUDIT 802).
 * What was done stands in a filled strip over the clips, at the left what, at the right to which clip or where; and the timeline itself shows it for the same
 * second and a half: what came, came back or was copied blinks, what is gone stays in dots, what only went later or earlier slides there, a dashed line where
 * bars went in or out. While something is held the same two places say what it would do, not filled, and the timeline is shown as it would be. Here are the
 * strip, those marks, the view that goes along with a held clip, and the two holds of a step: bars in or out with the wheel (803), and with Copy held a
 * paste that moves the rest later (804). ctl_arrn.c renders the loop */
#include "ctl_int.h"

#define NROW (FD_NT + 3)
#define NMK (FD_NARR + 2)
typedef struct { int n; fd_arr a[NMK]; } arr_was;
static arr_was g_was[NROW];                                     /* the items as they were before a change */
static struct {
    uint32_t t0, until, glide;                                  /* when the blinking begins; when all of it is over; when the view set off */
    int from, slides;                                           /* where from */
    int nb[NROW], ng[NROW], nd, dash[2], sat, sby, srows;       /* what blinks, what is gone, the dashed lines; the rows of srows from sat on went sby later */
    arr_mk b[NROW][NMK], g[NROW][NMK];
} M;
enum { BLINK_MS = 1200, SLIDE_MS = 250, SHOW_MS = 1500 };

/* ------------------------------------------------------------------ the strip */
void arr_strip(const char *what, const char *who)               /* done: filled, over the clips */
{
    toast(what, who);
    C.toast_cut = 1;
    if (C.pop == POP_ARR)                                       /* (a knob's value stood there) */
        C.pop = POP_NONE;
}
void arr_two(const char *what, const char *who)                 /* a value in the hand: the same two places, not filled */
{
    snprintf(C.arr_card[0], sizeof C.arr_card[0], "%s", what);
    snprintf(C.arr_card[1], sizeof C.arr_card[1], "%s", who);
    C.arr_card[2][0] = AC_TWO;
    C.pop = POP_ARR, C.pop_until = C.now + 1000u;
    C.toast_until = 0;
}
int c_arr_plain(void)                                           /* 1: the arranger's own view is what the screen shows: a message stands in it, not over it */
{
    return c_arr() && !C.ov && !C.tset && !c_arr_pages() && !(C.mute.down && C.mute.held) && C.pop != POP_ENC && C.pop != POP_TEXT;
}
/* BAR 35, BAR 35.3, BAR 35.3.2; 0:32.0 with TIME at seconds */
void arr_spot(int p16, char *out, int cap)
{
    char b[20];
    arr_place_card(p16, b, sizeof b);
    snprintf(out, (size_t)cap, P.tsec || p16 % 16 == 0 || strlen(b) > 6 ? "%s" : "BAR %s", b);
}

void arr_bars_say(int a, int n, char *out, int cap)             /* a stretch of the song: "bar 9", "bars 17 to 24"; with TIME at seconds, or between bar lines, its two places */
{
    if (!P.tsec && a % 16 == 0 && n % 16 == 0) snprintf(out, (size_t)cap, n <= 16 ? "bar %d" : "bars %d to %d", a / 16 + 1, (a + n) / 16);
    else {
        char x[40], y[40];
        arr_place_say(a, x, sizeof x), arr_place_say(a + n, y, sizeof y);
        snprintf(out, (size_t)cap, "%s to %s", x, y);
    }
}
/* the loop kept while it is off goes along with what is put in or cut, as the engine moves one that is on (803, 804) */
static struct { int a, n, a1, n1; } g_kept;                     /* .. before and after the last time, so an undo gives back what a cut took of it */
static void loop_kept(int at, int n)
{
    int a = C.arr_lpa, e = a + C.arr_lpn;
    g_kept.n = g_kept.n1 = 0;
    if (P.loop_n || !C.arr_lpn)
        return;
    if (n > 0) a += a >= at ? n : 0, e += e > at ? n : 0;
    else a = a <= at ? a : a >= at - n ? a + n : at, e = e <= at ? e : e >= at - n ? e + n : at;
    if (e > a) {
        g_kept.a = C.arr_lpa, g_kept.n = C.arr_lpn;
        C.arr_lpa = a, C.arr_lpn = e - a;
        g_kept.a1 = C.arr_lpa, g_kept.n1 = C.arr_lpn;
    }
}
static void loop_kept_back(int redo)                            /* undone, or redone: as it was, or by as much */
{
    const int a = redo ? g_kept.a : g_kept.a1, n = redo ? g_kept.n : g_kept.n1;
    if (n && !P.loop_n && C.arr_lpa == a && C.arr_lpn == n)
        C.arr_lpa = redo ? g_kept.a1 : g_kept.a, C.arr_lpn = redo ? g_kept.n1 : g_kept.n;
    else if (u_was_by && u_was_rows == 0x7ff && u_was_looped)
        loop_kept(u_was_at, u_was_by);
}

/* ------------------------------------------------------------------ the marks */
void arrm_was(void)                                             /* before a change: the timeline as it is */
{
    int h;
    for (h = 0; h < NROW; h++) {
        const fd_tline *tl = c_arr_tl(h);
        g_was[h].n = tl->na;
        memcpy(g_was[h].a, tl->arr, sizeof tl->arr[0] * tl->na);
    }
}
void arrm_quiet(void)                                           /* nothing marked any more: something is held, or something else is done */
{
    M.until = 0, M.slides = 0;
    memset(M.nb, 0, sizeof M.nb), memset(M.ng, 0, sizeof M.ng);
    M.nd = M.sby = M.srows = 0, M.sat = 0;
}
void arrm_blink(int row, int at, int len)
{
    if (row >= 0 && row < NROW && M.nb[row] < NMK)
        M.b[row][M.nb[row]].at = at, M.b[row][M.nb[row]++].len = len;
}
static void gone(int row, int at, int len)
{
    if (M.ng[row] < NMK)
        M.g[row][M.ng[row]].at = at, M.g[row][M.ng[row]++].len = len;
}
void arrm_dash(int at) { if (M.nd < 2) M.dash[M.nd++] = at; }
void arrm_slide(int at, int by, int rows) { M.sat = at, M.sby = by, M.srows = rows; }
/* a row's items as they would be with `by` sixteenths put in at `at` (under 0: taken out from there): what only went later or earlier is no difference */
static void later(const arr_was *o, arr_was *r, int at, int by)
{
    int i;
    r->n = 0;
    for (i = 0; i < o->n && r->n < NMK - 1; i++) {
        fd_arr x = o->a[i];
        const int a = (int)x.at, e = a + x.len, cut = by < 0 ? -by : 0;
        if (a >= at + cut)
            x.at = (uint32_t)(a + by), r->a[r->n++] = x;
        else if (e <= at)
            r->a[r->n++] = x;
        else {
            if (a < at)
                x.len = (uint16_t)(at - a), r->a[r->n++] = x;
            if (e > at + cut) {
                const int from = a > at + cut ? a : at + cut;
                x = o->a[i], x.off = (uint16_t)(x.off + from - a), x.at = (uint32_t)(from + by), x.len = (uint16_t)(e - from), r->a[r->n++] = x;
            }
        }
    }
}
static int same(const fd_arr *p, const fd_arr *q) { return p->at == q->at && p->len == q->len && p->clip == q->clip && p->off == q->off; }
static int piece(const fd_arr *q, const arr_was *o)             /* 1: q is what is left of one of o, cut shorter by what came: it did not come itself */
{
    int i;
    for (i = 0; i < o->n; i++) {
        const fd_arr *p = &o->a[i];
        if (q->at >= p->at && q->at + q->len <= p->at + p->len && q->off - p->off == (int)(q->at - p->at) && (q->clip == p->clip || (q->clip >= FD_NC && p->clip >= FD_NC && q->at > p->at)))
            return 1;
    }
    return 0;
}
/* the timeline as it is against what arrm_was kept, row by row, moved first as arrm_slide says: what came blinks, what went is dots. undo: what is there again
 * counts whole, a clip that was cut shorter too */
void arrm_diff(int undo)
{
    static arr_was moved, now;
    int h, i, k;
    for (h = 0; h < NROW; h++) {
        const fd_tline *tl = c_arr_tl(h);
        const arr_was *o = &g_was[h];
        if (M.sby && M.srows >> h & 1)
            later(o, &moved, M.sat, M.sby), o = &moved;
        now.n = tl->na;
        memcpy(now.a, tl->arr, sizeof tl->arr[0] * tl->na);
        for (i = 0; i < now.n; i++) {
            for (k = 0; k < o->n && !same(&now.a[i], &o->a[k]); k++)
                ;
            if (k == o->n && (undo || !piece(&now.a[i], o)))
                arrm_blink(h, (int)now.a[i].at, now.a[i].len);
        }
    }
    for (h = i = 0; h < NROW; h++)
        i += M.nb[h];
    for (h = 0; h < NROW && !M.sby && (undo || !i); h++) {
        const fd_tline *tl = c_arr_tl(h);
        now.n = tl->na;
        memcpy(now.a, tl->arr, sizeof tl->arr[0] * tl->na);
        for (i = 0; i < g_was[h].n; i++) {
            for (k = 0; k < now.n && !same(&g_was[h].a[i], &now.a[k]); k++)
                ;
            if (k == now.n)
                gone(h, (int)g_was[h].a[i].at, g_was[h].a[i].len);
        }
        i = 0;
    }
}
int c_arr_marked(void) { return C.now < M.until && !c_arr_would(); }
int c_arr_blink(int row, int at)                                /* what blinks: 1 filled, 0 not; -1: it does not, or not any more */
{
    const int d = C.now > M.t0 ? (int)(C.now - M.t0) : 0;
    int i;
    if (!c_arr_marked() || d >= BLINK_MS)
        return -1;
    for (i = 0; i < M.nb[row]; i++)
        if (M.b[row][i].at == at)
            return d / 200 % 2 == 0;
    return -1;
}
int c_arr_flash(int row, int at)                                /* 1: it blinks or did just now: drawn in front of the playhead as long as the strip stands */
{
    int i;
    for (i = 0; c_arr_marked() && i < M.nb[row]; i++)
        if (M.b[row][i].at == at)
            return 1;
    return 0;
}
int c_arr_gone(int row, const arr_mk **g)                       /* what is gone of a row, how many */
{
    *g = M.g[row];
    return c_arr_marked() ? M.ng[row] : 0;
}
static double ease(uint32_t t0)                                 /* 1 at first, 0 there */
{
    const double k = C.now <= t0 ? 0 : C.now - t0 >= SLIDE_MS ? 1 : (double)(C.now - t0) / SLIDE_MS;
    return (1 - k) * (1 - k);
}
double c_arr_slid(int row, int at)                              /* how far an item still is from its place, on its way there, in sixteenths */
{
    if (!c_arr_marked() || !M.sby || !(M.srows >> row & 1) || at < M.sat + (M.sby > 0 ? M.sby : 0))
        return 0;
    return -M.sby * ease(M.t0);
}
double c_arr_view(void)                                         /* the view's left edge as it is drawn, in 64ths: C.arr_at, or on its way there */
{
    return M.slides && C.now - M.glide < SLIDE_MS ? C.arr_at + (M.from - C.arr_at) * ease(M.glide) : C.arr_at;
}
int c_arr_dash(int i, int *at)                                  /* the dashed lines through the rows, one after the other */
{
    int a, n, k = 0;
    if (c_arr_gap(&a, &n) || c_arr_cutting(&a, &n)) {
        *at = i ? a + n : a;
        return i < 2;
    }
    if (C.bh_on) { *at = C.bh_at; return !i; }
    if (C.in_on && C.in_show) { *at = C.in_at; return !i; }
    if (c_arr_marked() && i < M.nd) { *at = M.dash[i]; return 1; }
    return k;
}
void arr_glide(int at)                                          /* the view goes there, sliding */
{
    if (at == C.arr_at)
        return;
    M.from = C.arr_at, M.glide = C.now, M.slides = 1;
    C.arr_at = at;
    arr_view_moved();
}
/* what was marked, shown, and the strip with it. None of it on the screen: the view goes there first (its rows, its bars), and the blinking begins as it is there */
void arrm_show(const char *what, const char *who)
{
    const int st = c_arr_step(), pad = 2 * st, w = 16 * st;
    int h, i, any = 0, in = 0, qa = -1, qr = -1, ta = -1, tr = -1;
    M.t0 = C.now, M.until = C.now + SHOW_MS, M.slides = 0;
    arr_strip(what, who);
    for (i = 0; i < M.nd; i++) {
        const int a = M.dash[i] * 4;
        any = 1, qa = qa < 0 ? a : qa, in |= a >= C.arr_at && a < C.arr_at + w;
    }
    for (h = 0; h < NROW && !M.nd; h++)
        any += M.nb[h];
    for (h = 0; h < NROW && !M.nd; h++) {
        const int k = any > 0 ? M.nb[h] : M.ng[h];
        const arr_mk *q = any > 0 ? M.b[h] : M.g[h];
        for (i = 0; i < k; i++) {
            const int a = q[i].at * 4, e = a + q[i].len * 4, t = a < C.arr_at + w && e > C.arr_at;
            if (qr < 0) qa = a, qr = h;
            if (t && tr < 0) ta = a, tr = h;
            in |= t && h >= C.arr_row && h < C.arr_row + 4;
        }
    }
    if (qa < 0 || in)
        return;
    if (tr >= 0) qa = ta, qr = tr;
    if (qr >= 0 && (qr < C.arr_row || qr >= C.arr_row + 4))
        C.arr_row = qr / 4 * 4;
    if (tr < 0) {
        const int to = (qa / pad - 1) * pad;
        arr_glide(to < 0 ? 0 : to);
        M.t0 += SLIDE_MS, M.until += SLIDE_MS, C.toast_until += SLIDE_MS;
    }
}

/* ------------------------------------------------------------------ undo and redo, from the arranger: which change, of what, and what it does to the timeline */
int arr_undo(int redo)
{
    static const char *const OFF[] = { " ITEM", " CLIPS", " ITEMS" };
    char w[32], a[32], on[24], s[48];
    const char *was;
    int i;
    arrm_was();
    C.ah_cancel = C.ah_on ? 1 : 0, C.ah_dt = C.ah_dr = C.ah_dl = C.ah_len = 0;      /* (what was held is called off with it) */
    arrm_off();
    was = cmdq(FC_UNDO, -1, -1, -1, redo, 0, 0, 0, 0, 0) && R.result ? u_was_what : 0;
    arrm_quiet();
    if (was)
        loop_kept_back(redo);
    if (!was) {
        arr_strip(redo ? "NOTHING TO REDO" : "NOTHING TO UNDO", "");
        say(redo ? "Nothing to redo" : "Nothing to undo");
        return 0;
    }
    snprintf(w, sizeof w, "%s", was);
    if (!u_was_on[0] && u_was_at < 0) {                         /* no change of clips: a value, a lane, a sound */
        snprintf(a, sizeof a, "%s %s", redo ? "REDO" : "UNDO", w);
        arr_strip(a, "");
        arr_name_say(a, s, sizeof s), say("%s", s);
        return 1;
    }
    if (!strncmp(w, "ITEM ", 5)) memmove(w, w + 5, strlen(w + 5) + 1);
    for (i = 0; i < 3; i++) {
        char *const e = w + strlen(w) - strlen(OFF[i]);
        if (strlen(w) > strlen(OFF[i]) && !strcmp(e, OFF[i])) *e = 0;
    }
    if (!strcmp(w, "DELETE")) snprintf(w, sizeof w, "CUT");
    if (u_was_at >= 0) arr_spot(u_was_at, on, sizeof on), arr_place_say(u_was_at, s, sizeof s);
    else snprintf(on, sizeof on, "%s", u_was_on), arr_name_say(on, s, sizeof s);
    if (u_was_by) {
        arrm_slide(u_was_at, u_was_by, u_was_rows), arrm_dash(u_was_at);
        arri_none();                                            /* (what was chosen is named by its place, and the places moved) */
    }
    arrm_diff(1);
    snprintf(a, sizeof a, "%s %s", redo ? "REDO" : "UNDO", w);
    arrm_show(a, on);
    arr_name_say(a, w, sizeof w);
    say("%s, %s", w, s);
    return 1;
}

/* ------------------------------------------------------------------ the view goes with what is in the hand, on the screen, the pads and the steps together. It stands while there
 * are two steps of room on the side it moves to, then goes a step a click, so the clip stands and the song passes by. Its start is always on the screen; one
 * longer than ten steps counts as ten. d: the clicks, 0 where it only has to be seen */
void arr_follow(int at16, int len16, int d)
{
    const int st = c_arr_step(), w = 16 * st, room = 2 * st, by = abs(d) * (st > 4 ? st : 4);
    const int a = at16 * 4, n = len16 * 4 < w - 3 * room ? len16 * 4 : w - 3 * room, e = a + n;
    int go;
    if (d > 0 && e + room > C.arr_at + w)
        go = (e + room - C.arr_at - w + st - 1) / st * st, C.arr_at += go < by ? go : by;
    if (d < 0 && a - room < C.arr_at)
        go = (C.arr_at - a + room + st - 1) / st * st, C.arr_at -= go < by ? go : by, C.arr_at = C.arr_at < 0 ? 0 : C.arr_at;
    if (a < C.arr_at || a >= C.arr_at + w)
        C.arr_at = a > room ? (a - room) / st * st : 0;
    M.slides = 0;
    arr_view_moved();
}

/* ------------------------------------------------------------------ a step held with the wheel: bars put in there, or taken out (803) */
static int nbars(int n) { return n < 0 ? -n : n; }
static void bars_said(void)
{
    char l[24], a[32];
    const int n = nbars(C.bh_n), b = C.bh_at / 16 + 1;
    arr_len_say(n * 16, l, sizeof l);
    if (!n) say("No bars");
    else if (C.bh_n > 0) say("Add %s", l);
    else if (P.tsec) arr_place_say(C.bh_at, a, sizeof a), say("Cut %s, from %s", l, a);
    else if (n == 1) say("Cut %s, bar %d", l, b);
    else say("Cut %s, bars %d to %d", l, b, b + n - 1);
}
static int bars_step(void)                                      /* the one step that is held for them, or -1 */
{
    int i, s = -1;
    for (i = 0; i < 16; i++)
        if (C.step[i].down) {
            if (s >= 0 || C.step[i].used)
                return -1;
            s = i;
        }
    return s;
}
static void bars_begin(int i)
{
    C.bh_on = i + 1, C.bh_at = c_arr_step16(i) / 16 * 16, C.bh_n = 0;
    C.step[i].held = 1;
    arrm_quiet(), C.toast_until = 0;
}
static void bars_do(void)                                       /* the step let go: done, one step of undo */
{
    const int at = C.bh_at, n = nbars(C.bh_n) * 16, add = C.bh_n > 0;
    char l[16], a[24], what[32], ls[32], as[48];
    C.bh_on = 0;
    if (!n)
        return;
    arrm_quiet(), arrm_was();
    if (!cmd(FC_ARR_BARS, -1, -1, !add, at, n, 0))
        return;
    arri_none();
    loop_kept(at, add ? n : -n);
    arrm_dash(at);
    if (add) arrm_dash(at + n);                                 /* (they were shown there already: nothing slides) */
    else arrm_slide(at, -n, 0x7ff);
    arr_len_card(n, l, sizeof l), arr_spot(at, a, sizeof a), arr_len_say(n, ls, sizeof ls), arr_place_say(at, as, sizeof as);
    snprintf(what, sizeof what, "%s %s", add ? "ADDED" : "CUT", l);
    arrm_show(what, a);
    say("%s %s at %s", add ? "Added" : "Cut", ls, as);
}
int c_arr_gap(int *a, int *n)                                   /* bars that would go in: where, how long */
{
    if (arri_list_bars() > 0) { *a = (int)P.loop_a, *n = (int)P.loop_n; return 1; }      /* (the song's list on ADD BARS: over the loop) */
    if (!C.bh_on || C.bh_n <= 0) return 0;
    *a = C.bh_at, *n = C.bh_n * 16;
    return 1;
}
int c_arr_cutting(int *a, int *n)                               /* .. that would be cut out */
{
    if (arri_list_bars() < 0) { *a = (int)P.loop_a, *n = (int)P.loop_n; return 1; }
    if (!C.bh_on || C.bh_n >= 0) return 0;
    *a = C.bh_at, *n = -C.bh_n * 16;
    return 1;
}

/* ------------------------------------------------------------------ Copy held and a step: what is copied laid there on the tracks it came from, and everything from there on
 * later by its length in whole bars (804). The step kept held, the wheel picks which rows go later: left every one, right its own */
static int in_rows(void)                                        /* the rows it comes from, a bit each */
{
    int i, m = 0, row, off, len, clip;
    const char *nm;
    for (i = 0; fd_held_item(i, &row, &off, &len, &clip, &nm); i++)
        m |= 1 << row;
    return m;
}
static int in_count(void) { int m = in_rows(), n = 0; for (; m; m >>= 1) n += m & 1; return n; }
static void in_said(int first)
{
    char a[48];
    const char *const all = C.set_own ? in_count() > 1 ? "only its tracks" : "only its track" : "all tracks";
    arr_place_say(C.in_at, a, sizeof a);
    if (first) say("Paste at %s. Shift %s", a, all);
    else say("Shift %s", all);
}
static void in_begin(int i)
{
    C.copy.used = 1;
    if (C.ccb_has) {                                            /* a clip copied in Session Mode since: held as one clip, once through */
        fd_cmd k;
        memset(&k, 0, sizeof k);
        k.op = FC_ARR_GROUP, k.t = (int16_t)C.ccb_t, k.c = (int16_t)C.ccb_c, k.dv = -1, k.pad = -1, k.a = 3;
        if (!arrm_cmd(&k)) {
            C.step[i].used = 1;
            return;
        }
        C.acb = 1, C.acb_row = C.ccb_t, C.acb_mrow = -1, C.acb_fresh = C.acb_wait = 0;      /* (what is held is that one now, on its own row, whatever becomes of the other) */
    } else if (!C.acb) {
        C.step[i].used = 1;
        arrm_quiet(), arr_strip("NOTHING COPIED", "");
        say("Nothing copied yet. Hold Copy and press a clip");
        return;
    }
    C.in_on = i + 1, C.in_at = c_arr_step16(i), C.in_show = 0;
}
static void in_do(void)
{
    const int at = C.in_at, shown = C.in_show, all = !C.set_own, own = in_count();
    fd_cmd k;
    char a[24], l[32], as[48], nm[16], w[32];
    int i, n, row, off, len, clip, span = fd_held_span();
    const char *q;
    C.in_on = C.in_show = 0;
    arrm_quiet(), arrm_was();
    memset(&k, 0, sizeof k);
    k.op = FC_ARR_GROUP, k.t = k.c = k.dv = k.pad = -1, k.a = 6, k.b = at, k.v = (float)all;
    if (!arrm_cmd(&k))
        return;
    C.acb_fresh = C.acb_wait = 0, C.ccb_hold = C.ccb_wait = 0;  /* (pasted: nothing waits for a pad) */
    if (all)
        loop_kept(at, span);
    arri_none();
    for (n = 0; fd_held_item(n, &row, &off, &len, &clip, &q); n++) {
        arrm_blink(row, at + off, len);
        if (C.arr_nsel < ARR_NSEL)                              /* (and chosen: what is done next is done to them) */
            C.arr_sel[C.arr_nsel].row = (int8_t)row, C.arr_sel[C.arr_nsel++].at = at + off;
        snprintf(nm, sizeof nm, "%s", q);
    }
    if (n == 1)
        arr_choose(C.arr_sel[0].row);
    if (!shown)
        arrm_slide(at, span, all ? 0x7ff : in_rows());
    arr_spot(at, a, sizeof a), arr_place_say(at, as, sizeof as), arr_len_say(span, l, sizeof l);
    arrm_show("PASTED", a);
    if (n == 1) arr_name_say(nm, w, sizeof w);
    else snprintf(w, sizeof w, "%d items", n);
    i = own > 1;
    say("Pasted %s at %s. %s from there on %s %s later", w, as, all ? "Every track" : i ? "Those tracks" : "That track", !all && i ? "are" : "is", l);
}

/* ------------------------------------------------------------------ what those holds take */
int arrm_step(int i)                                            /* a step pressed. 1: taken */
{
    if (C.in_on || (C.bh_on && C.bh_n)) {                       /* (another step while one is held for bars or a paste) */
        C.step[i].used = 1;
        return 1;
    }
    C.bh_on = 0;                                                /* (nothing turned yet: two steps are the loop, as ever) */
    if (C.copy.down && !C.ln_on && !c_arr_pages()) {
        in_begin(i);
        return 1;
    }
    return 0;
}
int arrm_step_up(int i)
{
    if (C.step[i].used && (C.in_on == i + 1 || C.bh_on == i + 1)) {      /* (something else was opened or begun over it: nothing is done, 805) */
        C.in_on = C.in_show = C.bh_on = 0;
        return 1;
    }
    if (C.in_on == i + 1) {
        in_do();
        return 1;
    }
    if (C.bh_on == i + 1) {
        bars_do();
        return 1;
    }
    return 0;
}
int arrm_wheel(int d)
{
    const int s = C.ln_on || c_arr_pages() || C.ah_on ? -1 : bars_step();
    if (C.in_on) {
        C.in_show = 1, C.set_own = d > 0;
        in_said(0);
        return 1;
    }
    if (!C.bh_on && s >= 0)
        bars_begin(s);
    if (!C.bh_on)
        return 0;
    C.bh_n = clampi(C.bh_n + d, -32, 32);
    bars_said();
    return 1;
}
int arrm_back(void)                                             /* Back: called off, nothing changed */
{
    if (C.bh_on) {
        C.step[C.bh_on - 1].used = 1, C.bh_on = 0;
        arr_strip("NOT CHANGED", "");
        say("Not changed");
        return 1;
    }
    if (C.in_on) {
        C.step[C.in_on - 1].used = 1, C.in_on = C.in_show = 0;
        arr_strip("NOT PASTED", "");
        say("Not pasted");
        return 1;
    }
    return 0;
}
void arrm_off(void)                                             /* called off with something else: an undo, the arranger left */
{
    int i;
    for (i = 0; i < 16; i++)
        C.step[i].used = 1;
    C.bh_on = C.in_on = C.in_show = 0;
}
int c_arr_hands(void) { return (C.ah_on && !C.ah_cancel) || C.bh_on || C.in_on || C.rn_on; }      /* something is held that has its place on the screen: the view does not run after the playhead */
int c_arr_would(void)                                           /* the timeline is shown as it would be */
{
    return (C.ah_on && C.ah_held && !C.ah_cancel) || C.ak_on || C.bh_on || C.in_show || C.rn_on;
}
void arrm_tick(void)
{
    const int s = C.ln_on || C.loop.down || C.ah_on || C.ov || C.copy.down || C.rn_on ? -1 : bars_step();
    char a[48];
    if ((C.in_on || C.bh_on) && (C.ov || C.rn_on || !c_arr()))
        arrm_off();                                             /* (a list opened over it, RENDER, the arranger left) */
    if (C.in_on && !C.in_show && C.now - C.step[C.in_on - 1].t >= FD_HOLD_MS) {
        C.in_show = 1, arrm_quiet(), C.toast_until = 0;
        in_said(1);
    }
    if (s >= 0 && !C.bh_on && !C.in_on && C.now - C.step[s].t >= FD_HOLD_MS) {      /* nothing shows before the hold window */
        bars_begin(s);
        arr_place_say(C.bh_at, a, sizeof a);
        say("Bars, at %s", a);
    }
}

/* ------------------------------------------------------------------ what is held, applied to a row's items (c_arr_items ends with it) */
static void covered(arr_vi *v, int at, int end)                /* what is laid there covers this one: as m_arr_lay does it */
{
    const int e = v->at + v->len;
    if (e <= at || v->at >= end)
        return;
    if (v->at < at) v->len = at - v->at;
    else if (e > end) v->at = end, v->len = e - end;
    else v->len = 0;
}
void c_arr_cover(arr_vi *o, int n, int at, int end)
{
    int i;
    for (i = 0; i < n; i++)
        if (!(o[i].flags & (VI_HELD | VI_GHOST)))
            covered(&o[i], at, end);
}
int arrm_items(int row, arr_vi *o, int n, int max)
{
    int i, k, a = 0, by = 0;
    if (c_arr_gap(&a, &by) || (C.in_show && (!C.set_own || in_rows() >> row & 1) && (a = C.in_at, by = fd_held_span(), 1)))
        for (i = 0, k = n; i < k; i++) {                        /* room made there: what lies across it is two */
            if (o[i].at >= a)
                o[i].at += by;
            else if (o[i].at + o[i].len > a && n < max)
                o[n] = o[i], o[n].at = a + by, o[n++].len = o[i].at + o[i].len - a, o[i].len = a - o[i].at;
        }
    if (C.in_show) {
        int r, off, len, clip;
        const char *nm;
        for (i = 0; i < n; i++)                                 /* (what is chosen is not what is pasted: only that is filled) */
            o[i].flags &= (uint8_t)~VI_SEL;
        for (i = 0; fd_held_item(i, &r, &off, &len, &clip, &nm) && n < max; i++)
            if (r == row) {
                const arr_vi v = { C.in_at + off, len, clip, -1, row, VI_SEL | VI_HELD, nm };
                o[n++] = v;
            }
    }
    if (C.in_show || C.ak_on || C.ah_dt || C.ah_dr || C.ah_dl || C.ah_len) {
        short lie[FD_NARR * 2];                                 /* (those that can be covered: with the whole song held there are none, 657) */
        int m = 0, j;
        for (i = 0; i < n; i++)
            if (!(o[i].flags & (VI_HELD | VI_GHOST)))
                lie[m++] = (short)i;
        for (i = 0; i < n && m; i++)
            if (o[i].flags & VI_HELD)
                for (j = 0; j < m; j++)
                    covered(&o[lie[j]], o[i].at, o[i].at + o[i].len);
    }
    for (i = k = 0; i < n; i++)
        if (o[i].len > 0)
            o[k++] = o[i];
    return k;
}
int c_arr_loop(int *a, int *n)                                  /* the loop as it would be. 1: on */
{
    int at, by, on = P.loop_n != 0;
    *a = on ? (int)P.loop_a : C.arr_lpa, *n = on ? (int)P.loop_n : C.arr_lpn;
    if (*n && ((C.bh_on && c_arr_gap(&at, &by)) || (C.in_show && !C.set_own && (at = C.in_at, by = fd_held_span(), 1)))) {
        if (*a >= at) *a += by;
        else if (*a + *n > at) *n += by;
    }
    return on;
}
/* the two places over the clips while something is in the hand: 0 nothing, 1 both, 2 a held clip's: where it is and its row before the small map */
int c_arr_words2(char *l, char *r, int cap)
{
    l[0] = r[0] = 0;
    if (c_rn_words(l, r, cap))
        return 1;
    if (C.bh_on) {
        char b[16];
        arr_len_card(nbars(C.bh_n) * 16, b, sizeof b);
        if (C.bh_n) snprintf(l, (size_t)cap, "%s %s", C.bh_n > 0 ? "ADD" : "CUT", b);
        else snprintf(l, (size_t)cap, "BARS");
        arr_spot(C.bh_at, r, cap);
        return 1;
    }
    if (C.in_on && C.in_show) {
        snprintf(l, (size_t)cap, "PASTE"), snprintf(r, (size_t)cap, "%s", !C.set_own ? "ALL TRACKS" : in_count() > 1 ? "ITS TRACKS" : "ITS TRACK");
        return 1;
    }
    if (C.pop == POP_ARR && C.arr_card[2][0] == AC_TWO) {
        snprintf(l, (size_t)cap, "%s", C.arr_card[0]), snprintf(r, (size_t)cap, "%s", C.arr_card[1]);
        return 1;
    }
    if (c_arr_holding() && !C.ah_cancel) {
        const int row = C.ah_row + C.ah_dr;
        if (C.ah_edge == 1) arr_len_card(c_arr_hold_len(), l, cap);
        else arr_spot(c_arr_hold_at(), l, cap);
        if (row < FD_NT) snprintf(r, (size_t)cap, "T%d", row + 1);
        else snprintf(r, (size_t)cap, "%c", "ABM"[(row - FD_NT) % 3]);
        return 2;
    }
    return 0;
}
int c_arr_front(void)                                           /* the row the header and the whole line are on: the chosen one; a held clip's, where it would be */
{
    return C.rn_on ? C.rn_row : c_arr_holding() && !C.ah_cancel ? C.ah_row + C.ah_dr : c_arr_row();
}
