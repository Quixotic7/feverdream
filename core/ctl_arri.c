/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* The control layer (core/ctl_core.c), its part: the arranger's items on the Move (docs/mockups/arranger-move/NOTES.md, M0-AUDIT 622).
 * A pad's click chooses the item there at once, its double click opens its notes; held, the wheel moves it, a second pad sets an end,
 * a step cuts it, Plus / Minus take it to another row. An item moves when it is let go: while it is held the lights, the screen and the
 * strip show where it would land, and the command goes at the release, one step of undo; Back before that calls it off (rule 4). An
 * empty pad held: the row's clips on the wheel, laid at the let go. Copy and Delete held with a pad or a wheel press; the Session
 * button held with pads chooses several. Knobs 1 to 4 are the chosen item's START, LENGTH, LEFT EDGE and CLIP, sent when let go.
 * The view of the items with what is held applied (c_arr_items) is what the screen and the lights draw. ctl_arr.c is the rest */
#include "ctl_int.h"
int fd_ctl_cmd(const fd_cmd *k, const void *blob, int nblob, fd_reply *r);      /* app.c: done at once (ctl_core.c says so too) */

static int step16(void) { return c_arr_step() >= 4 ? c_arr_step() / 4 : 1; }     /* the grid in sixteenths: the two finest land on the sixteenth */
static int rowh(int row) { return row < FD_NT ? row : FD_NT + (row - FD_NT) % 3; }
static int is_sel(int row, int at)
{
    int i;
    for (i = 0; i < C.arr_nsel; i++)
        if (C.arr_sel[i].row == row && C.arr_sel[i].at == at)
            return 1;
    return 0;
}
static int item_idx(int row, int at)                            /* the item that starts there, or -1 */
{
    const fd_tline *tl = c_arr_tl(row);
    int i;
    for (i = 0; i < tl->na; i++)
        if ((int)tl->arr[i].at == at)
            return i;
    return -1;
}
static int pad_place(int pad, int *row, int *a16, int *b16)   /* a pad's row and its stretch of time, in sixteenths; 0: no row there */
{
    const int r = 3 - pad / 8, col = pad % 8, st = c_arr_step();
    *row = C.arr_row + r;
    *a16 = (C.arr_at + col * 2 * st) / 4, *b16 = (C.arr_at + (col + 1) * 2 * st) / 4;
    if (*b16 <= *a16)
        *b16 = *a16 + 1;
    return *row <= FD_NT + 2;
}
static int pad_item(int pad)                                    /* the item a pad stands on: one that starts in it, else one that goes on through it; -1 */
{
    int row, a, b, i, hit = -1;
    const fd_tline *tl;
    if (!pad_place(pad, &row, &a, &b))
        return -1;
    tl = c_arr_tl(row);
    for (i = 0; i < tl->na; i++) {
        if (a <= (int)tl->arr[i].at && (int)tl->arr[i].at < b)
            return i;
        if ((int)tl->arr[i].at < a && a < (int)(tl->arr[i].at + tl->arr[i].len))
            hit = i;
    }
    return hit;
}

/* ------------------------------------------------------------------ the items as they would be, what is held applied */
static int moving(int row, int at)                              /* moves with the held item: it, or all chosen when it is one of them */
{
    if (C.ah_on != 1)
        return 0;
    if (C.ah_row == row && C.ah_at == at)
        return 1;
    return C.arr_nsel > 1 && is_sel(C.ah_row, C.ah_at) && is_sel(row, at);
}
int c_arr_items(int row, arr_vi *out, int max)
{
    int n = 0, r, i, k, all, ats[ARR_NSEL];
    for (r = 0; r < FD_NT + 3 && n < max; r++) {
        const fd_tline *tl = c_arr_tl(r);
        if (r != row && !(C.ah_on == 1 && C.ah_dr && r + C.ah_dr == row))     /* (another row's: only one on its way here) */
            continue;
        for (i = k = 0; i < C.arr_nsel; i++)                      /* (the chosen ones of this row alone, looked through once: 657) */
            if (C.arr_sel[i].row == r)
                ats[k++] = C.arr_sel[i].at;
        all = C.ah_on == 1 && C.arr_nsel > 1 && is_sel(C.ah_row, C.ah_at);
        for (i = 0; i < tl->na && n < max; i++) {
            const fd_arr *a = &tl->arr[i];
            int sel = 0, j, mv;
            arr_vi v;
            for (j = 0; j < k && !sel; j++)
                sel = ats[j] == (int)a->at;
            mv = C.ah_on == 1 && ((C.ah_row == r && C.ah_at == (int)a->at) || (all && sel));
            v.at = (int)a->at, v.len = a->len, v.clip = a->clip, v.idx = i, v.row0 = r, v.nm = 0, v.flags = (uint8_t)((sel ? VI_SEL : 0) | (a->clip >= FD_NC ? VI_OWN : 0) | (c_arr_recording(r, a->clip) ? VI_REC : 0));
            if (C.ak_on && C.arr_nsel == 1 && sel) {            /* a knob of the chosen item turned: where it would be */
                if (C.ak_on == 1) v.at = C.ak_val;
                else if (C.ak_on == 2) v.len = C.ak_val;
                else if (C.ak_on == 3) v.len = v.at + v.len - C.ak_val, v.at = C.ak_val;
                else if (C.ak_on == 4) v.clip = C.ak_val, v.flags = (uint8_t)(v.flags & ~VI_OWN);
                v.flags |= VI_HELD;
            }
            const arr_vi was = v;
            if (mv && C.ah_held)                                /* in the hand: in front (802) */
                v.flags |= VI_HELD;
            if (mv && C.ah_held && C.ah_row == r && C.ah_at == (int)a->at)      /* the held one's ends as a second pad set them (662) */
                v.at += C.ah_dl, v.len = C.ah_len ? C.ah_len : v.len;
            if (r == row && n < max && (v.at != was.at || v.len != was.len || (mv && (C.ah_dt || C.ah_dr)))) {      /* where it was, or as long as it was: dots */
                arr_vi g = was;
                g.flags = VI_GHOST;
                out[n++] = g;
            }
            if (mv && (C.ah_dt || C.ah_dr)) {
                if (r + C.ah_dr == row && n < max) {
                    v.at += C.ah_dt;
                    out[n++] = v;
                }
            } else if (r == row)
                out[n++] = v;
        }
    }
    {                                                             /* sound arriving on the row's timeline: its item is laid when it ends, so it is drawn as it grows (624) */
        const fd_rec *q = rc_get();
        if (row < FD_NT && q->c < 0 && q->t == row && (q->state == RC_ON || q->state == RC_END) && Q.apos >= q->at && n < max) {
            const arr_vi v = { q->at, Q.apos - q->at + 1, -1, -1, row, VI_REC, 0 };
            out[n++] = v;
        }
    }
    return arrm_items(row, out, n, max);                          /* what is held, applied to the others: covered, moved later (802 to 804) */
}

/* ------------------------------------------------------------------ commands: each a step of undo of its own, refused in the engine's words */
static int arrcmd(int op, int t, int a, int b, int d, float v, int pad, const void *blob, int nblob)
{
    fd_cmd k;
    memset(&k, 0, sizeof k);
    k.op = (uint16_t)op, k.t = (int16_t)t, k.c = -1, k.dv = -1, k.pad = (int16_t)pad, k.a = a, k.b = b, k.d = d, k.v = v;
    if (!fd_ctl_cmd(&k, blob, nblob, &R)) {
        refused();
        return 0;
    }
    return 1;
}
int arrm_cmd(const fd_cmd *k)
{
    if (fd_ctl_cmd(k, 0, 0, &R))
        return 1;
    refused();
    return 0;
}
static int name5(uint8_t *b, int row, int at)                   /* one item, as ARR_GROUP names it */
{
    b[0] = (uint8_t)rowh(row), b[1] = (uint8_t)at, b[2] = (uint8_t)(at >> 8), b[3] = (uint8_t)(at >> 16), b[4] = (uint8_t)(at >> 24);
    return 1;
}
static int names(uint8_t *b, int moving_only)                   /* the chosen items (or those moving, the held one first), five bytes each */
{
    int i, n = moving_only ? name5(b, C.ah_row, C.ah_at) : 0;
    for (i = 0; i < C.arr_nsel; i++) {
        const int row = C.arr_sel[i].row, at = C.arr_sel[i].at;
        if (moving_only && (!moving(row, at) || (row == C.ah_row && at == C.ah_at)))
            continue;
        n += name5(b + n * 5, row, at);
    }
    return n;
}
static void item_name(int row, int at, char *out, int cap)
{
    const int i = item_idx(row, at);
    if (i < 0) snprintf(out, (size_t)cap, "ITEM");
    else c_arr_name(row, i, out, cap);
}
void arr_name_say(const char *nm, char *out, int cap)       /* SUB 1 -> Sub 1 */
{
    int i;
    snprintf(out, (size_t)cap, "%s", nm);
    for (i = 1; out[i]; i++)
        out[i] = (char)tolower((unsigned char)out[i]);
}
static void tag(const char *t)                                  /* the header's left: the chosen item's name for a second */
{
    snprintf(C.arr_tag, sizeof C.arr_tag, "%s", t);
    C.arr_tag_until = C.now + 1000u;
}

/* ------------------------------------------------------------------ choosing */
static void ak_send(void);                                      /* a knob's change not sent yet goes to the item it was turned for, before the choice changes (678) */
static void sel_none(void) { ak_send(), C.arr_nsel = 0; }
void arri_none(void) { C.arr_nsel = 0, C.ak_on = 0; }
static void sel_one(int row, int at)
{
    ak_send();
    C.arr_nsel = 1, C.arr_sel[0].row = (int8_t)row, C.arr_sel[0].at = at, C.ak_on = 0;
    arr_choose(row);
}
static void sel_toggle(int row, int at)
{
    int i;
    ak_send();
    for (i = 0; i < C.arr_nsel; i++)
        if (C.arr_sel[i].row == row && C.arr_sel[i].at == at) {
            C.arr_sel[i] = C.arr_sel[--C.arr_nsel];
            return;
        }
    if (C.arr_nsel < ARR_NSEL)
        C.arr_sel[C.arr_nsel].row = (int8_t)row, C.arr_sel[C.arr_nsel].at = at, C.arr_nsel++;
}
void arri_chosen_say(char *out, int cap)                        /* "Sub 1"; "3 items" */
{
    char nm[16];
    const int i = C.arr_nsel == 1 ? item_idx(C.arr_sel[0].row, C.arr_sel[0].at) : -1;
    if (i < 0) snprintf(out, (size_t)cap, "%d item%s", C.arr_nsel, C.arr_nsel == 1 ? "" : "s");
    else c_arr_name(C.arr_sel[0].row, i, nm, sizeof nm), arr_name_say(nm, out, cap);
}
static void chosen_said(void)
{
    char nm[16], w[16], b[96];
    const int row = C.arr_sel[0].row, at = C.arr_sel[0].at, i = item_idx(row, at);
    const fd_tline *tl = c_arr_tl(row);
    if (C.arr_nsel != 1 || i < 0) {
        char t[16];
        snprintf(t, sizeof t, "%d ITEMS", C.arr_nsel);
        if (C.arr_nsel) tag(t);
        say(C.arr_nsel ? "%d items" : "Nothing chosen", C.arr_nsel);
        return;
    }
    c_arr_name(row, i, nm, sizeof nm), arr_name_say(nm, w, sizeof w);
    tag(nm);
    {
        const int e = (int)(tl->arr[i].at + tl->arr[i].len);
        if (P.tsec) {
            char x[40], y[40];
            arr_place_say(at, x, sizeof x), arr_place_say(e, y, sizeof y);
            snprintf(b, sizeof b, "%s to %s", x, y);
        } else if (at % 16 == 0 && e % 16 == 0) snprintf(b, sizeof b, e - at == 16 ? "bar %d" : "bars %d to %d", at / 16 + 1, e / 16);
        else arr_place_say(at, b, sizeof b);
    }
    say("%s, %s, %s", w, tl->arr[i].clip >= FD_NC ? "its own" : "linked", b);
}
/* the item's notes: the track's pads, on that item's clip (docs/mockups/arranger-move "its notes"); an item with a clip of its own shows
 * that clip, one of the timeline's (16 to 79), on the steps and the clip's pages */
void arri_notes(int row, int at)
{
    const int i = item_idx(row, at);
    const fd_tline *tl = c_arr_tl(row);
    char nm[16], w[16];
    if (i < 0)
        return;
    sel_one(row, at);
    if (row >= FD_NT) {                                           /* a return's or the master's clip: their steps, as among the returns */
        if (!cmd(FC_SCLIP, -1, -1, row - FD_NT, 2, tl->arr[i].clip, 0))     /* (chosen, one of the timeline's own too, which LAUNCH does not take: 652) */
            return;
        C.spage[rowh(row)] = 0;
        arr_to_note();
        return;
    }
    if (tl->arr[i].clip >= FD_NC)
        oc_open(row, tl->arr[i].clip);
    else {
        oc_none();
        if (!cmd(FC_LAUNCH, row, tl->arr[i].clip, 4, 0, 0, 0))  /* chosen, not launched */
            return;
    }
    C.spage[row] = 0;
    arr_to_note();
    c_arr_name(row, i, nm, sizeof nm), arr_name_say(nm, w, sizeof w);
    say("%s's notes", w);
}

/* ------------------------------------------------------------------ the clipboard: what ARR_GROUP holds (3), laid by 4 */
static const char *clips_name(const char *nm, int n)            /* the strip's right place: one by its name, several by how many */
{
    static char b[16];
    if (n > 1) snprintf(b, sizeof b, "%d CLIPS", n);
    else snprintf(b, sizeof b, "%s", nm);
    return b;
}
static void copy_items(const uint8_t *b, int n, int row0, const char *nm, int cut)
{
    if (!arrcmd(FC_ARR_GROUP, -1, 3, 0, 0, 0, -1, b, n * 5))
        return;
    C.acb = 1, C.acb_row = row0, C.acb_t = C.now, C.ccb_has = 0, C.ccb_wait = 0, C.acb_fresh = !cut, C.acb_mrow = cut ? -1 : -2, C.acb_wait = 0;     /* (-2: the chosen ones were copied) */
    if (!cut) {
        char w[16];
        int i;
        arrm_quiet();
        for (i = 0; i < n; i++) {
            const int row = b[i * 5], at = (int)((uint32_t)b[i * 5 + 1] | (uint32_t)b[i * 5 + 2] << 8 | (uint32_t)b[i * 5 + 3] << 16 | (uint32_t)b[i * 5 + 4] << 24), k = item_idx(row, at);
            if (k >= 0)
                arrm_blink(row, at, c_arr_tl(row)->arr[k].len);
        }
        arrm_show("COPIED", clips_name(nm, n));
        arr_name_say(nm, w, sizeof w);
        say("%s copied. Press an empty pad to put it there", w);
    }
}
static int clip_len16(int row, int c);
static void pasted(void) { C.acb_fresh = C.acb_wait = 0, C.ccb_hold = C.ccb_wait = 0; }      /* pasted: nothing waits for a pad once Copy is let go, as in Session Mode (decided 22, 677) */
static void paste_at(int row, int at)
{
    char a[24];
    arrm_quiet(), arrm_was();
    if (C.ccb_has) {                                              /* a clip copied in Session Mode since pastes here too: laid as its clip */
        const int len = clip_len16(C.ccb_t, C.ccb_c);
        if (arrcmd(FC_ARR_LAY, rowh(row), at, len, C.ccb_c, 0, C.ccb_t == rowh(row) ? -1 : C.ccb_t, 0, 0)) {
            pasted();
            arr_spot(at, a, sizeof a), arrm_diff(0), arrm_show("PASTED", a);
            char p[48];
            arr_place_say(at, p, sizeof p), say("Clip %d pasted, %s", C.ccb_c + 1, p);
        }
        return;
    }
    if (!C.acb) {
        arr_strip("NOTHING COPIED", "");
        say("Nothing is copied yet. Copy held and a pad copies an item");
        return;
    }
    if (arrcmd(FC_ARR_GROUP, -1, 4, at, row - C.acb_row, 0, -1, 0, 0)) {
        char w[48];
        pasted();
        arr_place_say(at, w, sizeof w);
        arr_spot(at, a, sizeof a), arrm_diff(0), arrm_show("PASTED", a);
        say("Pasted, %s", w);
    }
}
static void cut_items(const uint8_t *b, int n, int row0, const char *nm)
{
    copy_items(b, n, row0, nm, 1);
    arrm_quiet(), arrm_was();
    if (C.acb && arrcmd(FC_ARR_GROUP, -1, 2, 0, 0, 0, -1, b, n * 5)) {
        char w[16];
        arrm_diff(0), arrm_show("CUT", clips_name(nm, n));
        arr_name_say(nm, w, sizeof w);
        say("%s cut", w);
        sel_none();
    }
}

/* ------------------------------------------------------------------ the pads */
static int g_lastpad = -1;                                      /* an item's quick click, for its double click */
static int g_lastrow, g_lastat;
static uint32_t g_lastup;
static void lay_list(int row)                                   /* the row's clips that hold something, from its chosen one */
{
    const int h = rowh(row), sel = row < FD_NT ? P.t[row].clip_sel % FD_NC : P.ssel[row - FD_NT] % FD_NC;
    int c, k;
    C.al_n = 0;
    for (k = 0; k < FD_NC; k++) {
        c = (sel + k) % FD_NC;
        if (row < FD_NT ? c_clip_has(row, c) : !m_clip_empty(&m_tclips(&P, h)[c]))
            C.al_list[C.al_n++] = (uint8_t)c;
    }
    C.al_new = row >= FD_NT || P.t[row].type != TY_AUDIO;         /* NEW CLIP last (613): an audio track's clips are recorded */
}
static int lay_new(void) { return C.al_new && C.al_cur == C.al_n; }
static void lay_name(char *nm, int cap)                         /* the clip the wheel is on */
{
    const int c = C.al_list[C.al_cur % (C.al_n ? C.al_n : 1)];
    const fd_clip *k = &m_tclips(&P, rowh(C.ah_row))[c];
    if (lay_new()) snprintf(nm, (size_t)cap, "NEW CLIP");
    else if (!C.al_n) snprintf(nm, (size_t)cap, "NO CLIPS");
    else if (k->name[0]) snprintf(nm, (size_t)cap, "%.11s", k->name);
    else snprintf(nm, (size_t)cap, "CLIP %d", c + 1);
}
int c_arr_laying(int *row, int *at, int *len, char *nm, int cap)
{
    if (C.ah_on != 2 || !C.ah_held || C.ah_cancel || !(C.al_n + C.al_new))
        return 0;
    *row = C.ah_row, *at = C.ah_at, *len = C.al_len;
    lay_name(nm, cap);
    return 1;
}
static int clip_len16(int row, int c)
{
    const fd_clip *k = &m_tclips(&P, rowh(row))[c % FD_NCA];
    const int n = (int)(((int64_t)k->len * q_step_ticks(k, 0) + FD_STEP / 2) / FD_STEP);     /* (once through, at its own speed) */
    return n > 0 ? n : 16;
}
static void lay_show(int speak)
{
    char nm[16], v[16], w[16], l[48];
    lay_name(nm, sizeof nm);
    arr_len_card(C.al_len, v, sizeof v);
    arr_two(nm, C.al_n + C.al_new ? v : "");                      /* (the clip itself in dots where it would be: c_arr_laying) */
    C.pop_until = C.now + 100000u;
    if (lay_new()) {
        if (speak) arr_len_say(C.al_len, l, sizeof l), say("New clip, %s", l);
        return;
    }
    if (!C.al_n) {
        if (speak) say("This row has no clips to lay. Make one in Session Mode");
        return;
    }
    if (speak) {
        arr_name_say(nm, w, sizeof w), arr_len_say(C.al_len, l, sizeof l);
        say("%s, clip %d of %d, %s", w, C.al_cur + 1, C.al_n, l);
    }
}
int c_arr_hold_at(void) { return C.ah_at + C.ah_dt + C.ah_dl; }   /* where the held item stands now, sent or not */
static int hold_len(void)
{
    const int it = item_idx(C.ah_row, C.ah_at);
    return C.ah_len ? C.ah_len : it >= 0 ? c_arr_tl(C.ah_row)->arr[it].len : 0;
}
int c_arr_hold_len(void) { return hold_len(); }
static int hold_edged(void) { const int n = C.ah_len; C.ah_len = 0; const int was = hold_len(); C.ah_len = n; return C.ah_dl || (n && n != was); }
static void edge_said(void)                                     /* the end a second pad set: how long it is now, or where it starts (on the screen it is that long, c_arr_words2) */
{
    char nm[16], w[16], l[48];
    item_name(C.ah_row, C.ah_at, nm, sizeof nm), arr_name_say(nm, w, sizeof w);
    if (C.ah_edge == 1) arr_len_say(hold_len(), l, sizeof l), say("%s, %s", w, l);
    else arr_place_say(c_arr_hold_at(), l, sizeof l), say("%s starts at %s", w, l);
}
/* all of the hold, sent: where it went and its ends, one command and one step of undo (662). What was held is held where it is now */
static void hold_send(void)
{
    const int at = C.ah_at, row = C.ah_row, to = at + C.ah_dt, edged = hold_edged(), len = hold_len(), start = c_arr_hold_at();
    uint8_t nb[ARR_NSEL * 5];
    int ok, k, n;
    if (!edged && !C.ah_dt && !C.ah_dr)
        return;
    n = (C.ah_dt || C.ah_dr) && C.arr_nsel > 1 && is_sel(row, at) ? names(nb, 1) : name5(nb, row, at);
    if (edged && !C.ah_dt && !C.ah_dr && !C.ah_dl)
        ok = arrcmd(FC_ARR_EDIT, rowh(row), at, 1, len, 0, -1, 0, 0);
    else if (edged && !C.ah_dt && !C.ah_dr && start + len == at + c_arr_tl(row)->arr[item_idx(row, at)].len)
        ok = arrcmd(FC_ARR_EDIT, rowh(row), at, 2, start, 0, -1, 0, 0);
    else if (edged) {
        fd_cmd g;                                                 /* (the first named, the held one, from v on, c long: 681) */
        memset(&g, 0, sizeof g);
        g.op = FC_ARR_GROUP, g.t = -1, g.dv = -1, g.pad = 1, g.c = (int16_t)len, g.b = C.ah_dt, g.d = C.ah_dr, g.v = (float)start;
        ok = fd_ctl_cmd(&g, nb, n * 5, &R);
        if (!ok) refused();
    } else if (n > 1)
        ok = arrcmd(FC_ARR_GROUP, -1, 0, C.ah_dt, C.ah_dr, 0, -1, nb, n * 5);
    else if (C.ah_dr)
        ok = arrcmd(FC_ARR_EDIT, rowh(row), at, 8, to, 0, rowh(row + C.ah_dr), 0, 0);
    else
        ok = arrcmd(FC_ARR_EDIT, rowh(row), at, 0, to, 0, -1, 0, 0);
    if (ok) {
        for (k = 0; k < C.arr_nsel; k++) {
            const int held = C.arr_sel[k].row == row && C.arr_sel[k].at == at;
            if (n > 1 || held)
                C.arr_sel[k].at += C.ah_dt + (held ? C.ah_dl : 0), C.arr_sel[k].row = (int8_t)(C.arr_sel[k].row + C.ah_dr);
        }
        if (C.arr_nsel == 1)
            arr_choose(C.arr_sel[0].row);
        C.ah_at = start, C.ah_row = row + C.ah_dr;
    }
    C.ah_dt = C.ah_dr = C.ah_dl = C.ah_len = 0;
}
static void hold_said(void)                                     /* the held item: its name, where it would land. On the screen it is there (802) */
{
    char nm[16], w[16], p[40];
    item_name(C.ah_row, C.ah_at, nm, sizeof nm);
    arr_name_say(nm, w, sizeof w), arr_place_say(c_arr_hold_at(), p, sizeof p);
    if (C.ah_dr) {
        const int r2 = C.ah_row + C.ah_dr;
        char rw[16];
        if (r2 < FD_NT) snprintf(rw, sizeof rw, "track %d", r2 + 1);
        else snprintf(rw, sizeof rw, "%s", r2 == FD_NT + 2 ? "the master" : r2 == FD_NT ? "return A" : "return B");
        say("%s, %s, %s", w, rw, p);
    } else
        say("%s, %s", w, p);
}
static void hold_quiet(void)                                    /* what is in the hand is what the screen shows now */
{
    arrm_quiet(), C.toast_until = 0, C.arr_tag_until = 0;
    if (C.pop == POP_ARR) C.pop = POP_NONE;
}
void arri_pad(int pad)
{
    int row, a, b, i;
    const fd_tline *tl;
    if (!pad_place(pad, &row, &a, &b))
        return;
    ak_send();                                                    /* (a knob turned and still held: what the pads show is what is there, 678) */
    tl = c_arr_tl(row);
    i = pad_item(pad);
    if (C.ah_on == 1 && C.ah_pad != pad) {                        /* an item held, another pad: its end there; one before it, its left edge (decided 3), from where it is shown
                                                                     * (decided 19). Nothing is sent before the let go, and nothing shows before the hold window (662, 663) */
        const int at = c_arr_hold_at(), len = hold_len();
        C.ah_used = 1;
        if (C.ah_cancel || item_idx(C.ah_row, C.ah_at) < 0 || row != C.ah_row + C.ah_dr)
            return;
        if (a >= at) C.ah_len = b - at, C.ah_edge = 1;
        else C.ah_dl += a - at, C.ah_len = at + len - a, C.ah_edge = 2;
        C.ah_len = C.ah_len > 999 * 16 ? 999 * 16 : C.ah_len;
        if (C.ah_held)
            hold_quiet(), edge_said();
        return;
    }
    if (C.ah_on == 2 && C.ah_pad != pad && row == C.ah_row && a > C.ah_at) {      /* laying, a later pad: it fills up to there */
        C.al_len = b - C.ah_at, C.al_set = 1;
        if (C.ah_held)                                            /* (within the hold window: kept, and shown with the rest as the window passes, 663) */
            lay_show(1);
        return;
    }
    if (C.ah_on)
        return;
    if (C.del.down) {                                             /* Delete held + a pad: that item out, cut */
        uint8_t nb[5];
        char nm[16];
        C.del.used = 1;
        if (i < 0)
            return;
        nb[0] = (uint8_t)rowh(row), nb[1] = (uint8_t)tl->arr[i].at, nb[2] = (uint8_t)(tl->arr[i].at >> 8), nb[3] = (uint8_t)(tl->arr[i].at >> 16), nb[4] = 0;
        c_arr_name(row, i, nm, sizeof nm);
        cut_items(nb, 1, row, nm);
        return;
    }
    if (C.copy.down) {                                            /* Copy held + an item: copied; + an empty pad: pasted there, again and again */
        C.copy.used = 1;
        if (i >= 0) {
            uint8_t nb[5];
            char nm[16];
            nb[0] = (uint8_t)rowh(row), nb[1] = (uint8_t)tl->arr[i].at, nb[2] = (uint8_t)(tl->arr[i].at >> 8), nb[3] = (uint8_t)(tl->arr[i].at >> 16), nb[4] = 0;
            c_arr_name(row, i, nm, sizeof nm);
            copy_items(nb, 1, row, nm, 0);
            C.acb_mrow = row, C.acb_mat = (int)tl->arr[i].at;
        } else
            paste_at(row, a);
        return;
    }
    if (C.toggle.down) {                                          /* the Session button held: several, a tap each (the left thumb's Shift) */
        C.toggle.used = 1;
        if (i >= 0) {
            sel_toggle(row, (int)tl->arr[i].at);
            chosen_said();
        }
        return;
    }
    if (i >= 0) {
        const int at = (int)tl->arr[i].at;
        if (g_lastpad >= 0 && g_lastrow == row && g_lastat == at && C.now - g_lastup <= FD_DOUBLE_MS) {     /* its double click: its notes */
            g_lastpad = -1;
            arri_notes(row, at);
            return;
        }
        if (!is_sel(row, at))                                     /* chosen at once: the double click starts with the same (rule 2) */
            sel_one(row, at), chosen_said();
        else if (C.arr_nsel == 1)
            chosen_said();
        C.ah_on = 1, C.ah_pad = pad, C.ah_row = row, C.ah_at = at, C.ah_dt = C.ah_dr = C.ah_dl = C.ah_len = C.ah_edge = 0, C.ah_used = 0, C.ah_held = 0, C.ah_t = C.now;
        C.ah_vat = C.arr_at, C.ah_vrow = C.arr_row;
        return;
    }
    if (C.acb_wait || (C.ccb_wait && C.ccb_has)) {                /* a paste waits: here */
        paste_at(row, a);                                         /* (refused: it goes on waiting, as in Session Mode) */
        return;
    }
    if (C.arr_nsel) {                                             /* an empty place: what is chosen is let go */
        sel_none();
        say("Nothing chosen");
    }
    C.ah_on = 2, C.ah_pad = pad, C.ah_row = row, C.ah_at = a, C.ah_used = 0, C.ah_held = 0, C.ah_t = C.now, C.ah_dt = C.ah_dr = C.ah_dl = C.ah_len = C.al_set = 0;
}
static void laid_show(int row, int at, const char *nm)          /* a clip laid: the words that stood there while it was held, filled, and it blinks */
{
    const int i = item_idx(row, at);
    char v[16];
    arrm_quiet();
    if (i < 0)
        return;
    arr_len_card(c_arr_tl(row)->arr[i].len, v, sizeof v);
    arrm_blink(row, at, c_arr_tl(row)->arr[i].len);
    arrm_show(nm, v);
}
static void new_laid(int row, int at)
{
    char nm[16], w[16], p[48];
    sel_one(row, at);
    item_name(row, at, nm, sizeof nm), arr_name_say(nm, w, sizeof w), arr_place_say(at, p, sizeof p);
    laid_show(row, at, nm);
    say("New clip laid, %s, %s", w, p);
}
void arri_pad_up(int pad)
{
    if (!C.ah_on || C.ah_pad != pad)
        return;
    if (C.ah_on == 1) {
        if (C.ah_cancel)
            ;
        else if (C.ah_held && (C.ah_dt || C.ah_dr || hold_edged())) {     /* let go: where it is shown, one step of undo (a second pad within the hold window alone changes nothing) */
            hold_send();
        } else if (!C.ah_used && !C.ah_held) {                    /* a quick click: for the double click */
            g_lastpad = pad, g_lastrow = C.ah_row, g_lastat = C.ah_at, g_lastup = C.now;
        }
    } else if (C.ah_on == 2 && C.ah_held && !C.ah_cancel && lay_new()) {      /* NEW CLIP: an empty one of the timeline's own */
        C.pop = POP_NONE, C.ah_on = 0;
        if (arrcmd(FC_ARR_NEW, rowh(C.ah_row), C.ah_at, C.al_len, 0, 0, -1, 0, 0))
            new_laid(C.ah_row, C.ah_at);
    } else if (C.ah_on == 2 && C.ah_held && !C.ah_cancel && C.al_n) {      /* laying: let go, laid (decided 4) */
        const int c = C.al_list[C.al_cur % C.al_n];
        char nm[16], w[16], p[40];
        C.pop = POP_NONE, C.ah_on = 0;
        if (arrcmd(FC_ARR_LAY, rowh(C.ah_row), C.ah_at, C.al_len, c, 0, -1, 0, 0)) {
            sel_one(C.ah_row, C.ah_at);
            item_name(C.ah_row, C.ah_at, nm, sizeof nm), arr_name_say(nm, w, sizeof w), arr_place_say(C.ah_at, p, sizeof p);
            laid_show(C.ah_row, C.ah_at, nm);
            say("%s laid, %s", w, p);
        }
    } else if (C.ah_on == 2 && C.pop == POP_ARR)
        C.pop = POP_NONE;
    C.ah_on = 0, C.ah_cancel = 0;
}
void arri_tick(void)
{
    int k;
    if (C.ov == OV_ARRI && C.ai_item && item_idx(C.ai_row, C.ai_at) < 0) {     /* the item its list is of is gone (Undo, a page): the list closes with it (658) */
        C.ov = OV_NONE;
        toast("ITEM GONE", "");
        say("That item is gone from the timeline");
    }
    if (C.ov == OV_NAME && C.nm_for == NM_CLIP && item_idx(C.ai_row, C.ai_at) < 0) {      /* .. and so does the name being written for it */
        C.ov = OV_NONE;
        toast("ITEM GONE", "");
        say("That item is gone from the timeline. No name was kept");
    }
    for (k = 0; k < C.arr_nsel; k++)                              /* a chosen item gone or moved from under it (Undo, a page): let go */
        if (item_idx(C.arr_sel[k].row, C.arr_sel[k].at) < 0 && !(C.ah_on == 1 && C.ah_used))
            C.arr_sel[k--] = C.arr_sel[--C.arr_nsel];
    if (C.ah_on && !C.ah_held && !C.ah_cancel && C.now - C.ah_t >= FD_HOLD_MS) {     /* nothing shows before the hold window (rule 2) */
        C.ah_held = 1;
        hold_quiet();
        if (C.ah_on == 1 && C.ah_edge)
            edge_said();
        else if (C.ah_on == 1)
            hold_said();
        else {
            lay_list(C.ah_row);
            C.al_cur = 0;
            if (!C.al_set) C.al_len = C.al_n ? clip_len16(C.ah_row, C.al_list[0]) : 16;
            lay_show(1);
        }
    }
}

/* ------------------------------------------------------------------ what else a held item takes: the wheel, Plus / Minus, Left / Right, a step */
int arri_wheel(int d)
{
    if (C.ah_on == 1 && !C.ah_cancel) {                           /* held: it moves, a step a click */
        C.ah_used = 1, C.ah_held = 1, C.ah_edge = 0;
        C.ah_dt += d * step16();
        if (c_arr_hold_at() < 0)
            C.ah_dt = -C.ah_at - C.ah_dl;
        hold_quiet();
        arr_follow(c_arr_hold_at(), hold_len(), d);               /* (the view goes with it: 802) */
        hold_said();
        return 1;
    }
    if (C.ah_on == 2 && C.ah_held && C.al_n + C.al_new > 0 && !C.ah_cancel) {    /* laying: the row's clips; the length follows the clip unless a pad set it */
        C.al_cur = clampi(C.al_cur + (d > 0 ? 1 : -1), 0, C.al_n + C.al_new - 1);
        if (!C.al_set) C.al_len = lay_new() ? 16 : clip_len16(C.ah_row, C.al_list[C.al_cur]);
        lay_show(1);
        return 1;
    }
    return 0;
}
int arri_rows(int d)                                            /* Plus / Minus with an item held: the row above or below */
{
    const int r2 = C.ah_row + C.ah_dr - d;
    if (C.ah_on != 1 || C.ah_cancel)
        return 0;
    C.ah_used = 1, C.ah_held = 1, C.ah_edge = 0;
    if (r2 < 0 || r2 > FD_NT + 2 || (r2 >= FD_NT) != (C.ah_row >= FD_NT)) {
        say("No row %s there for it", d > 0 ? "above" : "below");
        return 1;
    }
    C.ah_dr -= d;
    if (r2 < C.arr_row || r2 >= C.arr_row + 4)                  /* the bank with it */
        C.arr_row = r2 / 4 * 4;
    hold_quiet();
    arr_follow(c_arr_hold_at(), hold_len(), 0);
    hold_said();
    return 1;
}
int arri_arrows(int d)
{
    return arri_wheel(d);                                         /* a step earlier or later, as the wheel */
}
static void split_show(int row, int p)                          /* cut there: what begins at the cut blinks */
{
    const int k = item_idx(row, p);
    char v[24];
    arrm_quiet();
    if (k >= 0) arrm_blink(row, p, c_arr_tl(row)->arr[k].len);
    arr_spot(p, v, sizeof v);
    arrm_show("SPLIT", v);
}
int arri_step(int i)                                            /* an item held and a step: cut there (the steps inside it lit amber) */
{
    const int p = (C.arr_at + i * c_arr_step()) / 4;
    char w[40];
    if (C.ah_on != 1 || C.ah_cancel)
        return 0;
    C.ah_used = 1;
    if (item_idx(C.ah_row, C.ah_at) < 0 || p <= c_arr_hold_at() || p >= c_arr_hold_at() + hold_len()) {
        say("A cut falls inside the item");
        return 1;
    }
    if (C.ah_held)                                                /* (moved or its ends set in this hold: it is there first, then cut where it is shown, 662) */
        hold_send();
    if (arrcmd(FC_ARR_EDIT, rowh(C.ah_row), C.ah_at, 3, p, 0, -1, 0, 0)) {
        C.ah_vat = C.arr_at, C.ah_vrow = C.arr_row, C.ah_edge = 0;      /* (Back from here on goes back to here) */
        split_show(C.ah_row, p);
        arr_place_say(p, w, sizeof w);
        say("Split at %s", w);
    }
    return 1;
}
int c_arr_cut_step(int i)                                       /* 1: step i lights amber, a place the held item can be cut */
{
    const int p = (C.arr_at + i * c_arr_step()) / 4;
    return C.ah_on == 1 && C.ah_held && item_idx(C.ah_row, C.ah_at) >= 0 && p > c_arr_hold_at() && p < c_arr_hold_at() + hold_len();
}
int c_arr_holding(void) { return C.ah_on == 1 && C.ah_held; }

/* ------------------------------------------------------------------ the wheel's press, and Back */
int arri_press(void)                                            /* 1: taken */
{
    uint8_t nb[ARR_NSEL * 5];
    char nm[16];
    int n;
    ak_send();
    n = names(nb, 0);
    if (arrl_press())                                             /* a lane open (623) */
        return 1;
    if (C.del.down) {                                             /* Delete held + a press: what is chosen, cut */
        C.del.used = 1;
        if (!n) { arr_strip("NOTHING CHOSEN", ""), say("Nothing chosen to delete"); return 1; }
        if (n == 1) item_name(C.arr_sel[0].row, C.arr_sel[0].at, nm, sizeof nm);
        else snprintf(nm, sizeof nm, "%d ITEMS", n);
        cut_items(nb, n, C.arr_sel[0].row, nm);
        return 1;
    }
    if (C.copy.down) {                                            /* Copy held + a press: what is chosen, copied */
        C.copy.used = 1;
        if (!n) { arr_strip("NOTHING CHOSEN", ""), say("Nothing chosen to copy"); return 1; }
        if (n == 1) item_name(C.arr_sel[0].row, C.arr_sel[0].at, nm, sizeof nm);
        else snprintf(nm, sizeof nm, "%d ITEMS", n);
        copy_items(nb, n, C.arr_sel[0].row, nm, 0);
        return 1;
    }
    if (C.arr_nsel > 1) {                                         /* (several have no notes and no list of their own) */
        chosen_said();
        return 1;
    }
    if (c_shift()) {                                              /* Shift + a press: all the item can do, as the page's right-click; nothing chosen, the song's list (623) */
        if (C.shift.down) C.shift.used = 1;
        C.ai_item = C.arr_nsel == 1;                              /* (it stays that item's list, or the song's, until it is closed: 658) */
        if (C.ai_item) C.ai_row = C.arr_sel[0].row, C.ai_at = C.arr_sel[0].at;
        ov_open(OV_ARRI);
        return 1;
    }
    if (C.arr_nsel == 1 && !c_shift()) {                          /* its notes */
        arri_notes(C.arr_sel[0].row, C.arr_sel[0].at);
        return 1;
    }
    arrl_open();                                                  /* nothing chosen: the row's lanes (623) */
    return 1;
}
int arri_back(void)                                             /* Back: a hold under way, a paste that waits, what is chosen */
{
    if (C.ah_on && !C.ah_cancel) {
        const int only = C.ah_on == 1 && !C.ah_dt && !C.ah_dr && hold_edged(), was = C.ah_held && (C.ah_on == 2 || C.ah_dt || C.ah_dr || only);
        C.ah_cancel = 1, C.ah_dt = C.ah_dr = C.ah_dl = C.ah_len = 0;
        C.pop = POP_NONE;
        if (C.ah_on == 1 && C.ah_held)                            /* the clip and the view go back (802) */
            C.arr_at = C.ah_vat, C.arr_row = C.ah_vrow, arr_view_moved();
        if (was)
            arr_strip(only ? "NOT CHANGED" : C.ah_on == 1 ? "NOT MOVED" : "NOT LAID", "");
        say(only ? "Not changed" : C.ah_on == 1 ? "Not moved" : "Not laid");
        return 1;
    }
    if (C.ak_on) {
        C.ak_on = 0, C.pop = POP_NONE;
        arr_strip("NOT CHANGED", "");
        say("Not changed");
        return 1;
    }
    if (C.acb_wait) {
        C.acb_wait = 0;
        say("Paste off");
        return 1;
    }
    if (C.arr_nsel) {
        sel_none();
        say("Nothing chosen");
        return 1;
    }
    return 0;
}
void arri_copy_up(void)                                         /* Copy let go after an item was copied: the paste waits for an empty pad */
{
    if (C.acb && C.acb_fresh)
        C.acb_wait = 1;
    C.acb_fresh = 0;
}
int c_arr_copied(int row, int at) { return C.acb && !C.ccb_has && (C.copy.down || C.acb_wait) && (C.acb_mrow == -2 ? is_sel(row, at) : C.acb_mrow == row && C.acb_mat == at); }     /* it blinks white */

/* ------------------------------------------------------------------ knobs 1 to 4: START, LENGTH, LEFT EDGE, CLIP of the chosen item, sent when let go */
static int ak_item(void) { return C.arr_nsel == 1 ? item_idx(C.arr_sel[0].row, C.arr_sel[0].at) : -1; }
static void ak_show(int i, int speak)
{
    const int row = C.arr_sel[0].row, it = ak_item();
    const fd_tline *tl = c_arr_tl(row);
    char v[16], w[40];
    int val;
    if (it < 0)
        return;
    val = C.ak_on == i + 1 ? C.ak_val : i == 0 || i == 2 ? (int)tl->arr[it].at : i == 1 ? tl->arr[it].len : tl->arr[it].clip;
    if (i == 0) arr_spot(val, v, sizeof v), arr_two("START", v);      /* (the clip itself changes under it: 802) */
    else if (i == 1) arr_len_card(val, v, sizeof v), arr_two("LENGTH", v);
    else if (i == 2) arr_spot(val, v, sizeof v), arr_two("LEFT EDGE", v);
    else {
        const fd_clip *k = &m_tclips(&P, rowh(row))[val % FD_NCA];
        if (k->name[0]) snprintf(v, sizeof v, "%.10s", k->name);
        else snprintf(v, sizeof v, val >= FD_NC ? "OWN CLIP" : "CLIP %d", val + 1);
        arr_two("CLIP", v);
    }
    if (speak) {
        if (i == 0) arr_place_say(val, w, sizeof w), say("Start, %s", w);
        else if (i == 1) arr_len_say(val, w, sizeof w), say("Length, %s", w);
        else if (i == 2) arr_place_say(val, w, sizeof w), say("Left edge, %s", w);
        else arr_name_say(v, w, sizeof w), say("Clip, %s", w);
    }
}
int arri_knob_touch(int i, int on)
{
    const int it = ak_item();
    if (i > 3)
        return 0;
    if (on) {
        if (it < 0) {
            if (C.pop == POP_ARR) C.pop = POP_NONE;
            return 1;
        }
        C.pop_enc = i;
        ak_show(i, 1);
        return 1;
    }
    if (C.ak_on == i + 1)                                         /* let go: sent, one step of undo */
        ak_send();
    return 1;
}
static void ak_send(void)                                       /* what a knob was turned to, to the item it was turned for; nothing pending: nothing */
{
    const int i = C.ak_on - 1, row = C.ak_row, at = C.ak_at, v = C.ak_val, it = C.ak_on ? item_idx(row, at) : -1;
    const fd_tline *tl = c_arr_tl(row);
    int k;
    C.ak_on = 0;
    if (it < 0)
        return;
    const int len = tl->arr[it].len;
    if ((i == 0 || i == 2) && v != at && arrcmd(FC_ARR_EDIT, rowh(row), at, i, v, 0, -1, 0, 0)) {
        for (k = 0; k < C.arr_nsel; k++)
            if (C.arr_sel[k].row == row && C.arr_sel[k].at == at)
                C.arr_sel[k].at = v;
    } else if (i == 1 && v != len)
        arrcmd(FC_ARR_EDIT, rowh(row), at, 1, v, 0, -1, 0, 0);
    else if (i == 3 && v != tl->arr[it].clip)                     /* another of the row's clips over the same bars */
        arrcmd(FC_ARR_LAY, rowh(row), at, len, v, 0, -1, 0, 0);
}
int arri_knob(int i, int d)
{
    int it, row;
    const fd_tline *tl;
    char v[16], w[40];
    int val;
    if (i > 3)
        return 0;
    if (C.ak_on && C.ak_on != i + 1)                              /* another knob was turned and is still held: its change first (678) */
        ak_send();
    it = ak_item(), row = C.arr_nsel ? C.arr_sel[0].row : 0, tl = c_arr_tl(row);
    if (it < 0)
        return 1;
    if (C.ak_on != i + 1)
        C.ak_on = i + 1, C.ak_row = row, C.ak_at = C.arr_sel[0].at, C.ak_val = i == 0 || i == 2 ? (int)tl->arr[it].at : i == 1 ? tl->arr[it].len : tl->arr[it].clip;
    val = C.ak_val;
    if (i == 0) val = clampi(val / step16() * step16() + d * step16(), 0, FD_ARR_END);
    else if (i == 1) val = clampi(val / step16() * step16() + d * step16(), step16(), 999 * 16);
    else if (i == 2) val = clampi(val / step16() * step16() + d * step16(), 0, (int)(tl->arr[it].at + tl->arr[it].len) - 1);
    else {                                                        /* CLIP: the row's clips that hold something, six clicks a clip */
        int n, j, at = 0;
        C.acc[i] += d, n = C.acc[i] / 6, C.acc[i] -= n * 6;
        lay_list(row);
        for (j = 0; j < C.al_n; j++)
            if (C.al_list[j] == val)
                at = j;
        if (n && C.al_n)
            val = C.al_list[clampi(at + n, 0, C.al_n - 1)];
    }
    C.ak_val = val;
    arrm_quiet();
    {                                                             /* (what is changed is on the screen: 802) */
        const int bank = row / 4 * 4;
        if (row < C.arr_row || row >= C.arr_row + 4) C.arr_row = bank;
        if (i == 0) arr_follow(val, tl->arr[it].len, d);
        else if (i == 1) arr_follow((int)tl->arr[it].at, val, d);
        else if (i == 2) arr_follow(val, 1, d);                   /* (the edge itself: the rest of it stands where it is) */
        else arr_follow((int)tl->arr[it].at, tl->arr[it].len, 0);
    }
    ak_show(i, 0);
    if (i == 0 || i == 2) arr_place_say(val, w, sizeof w), say("%s", (w[0] = (char)toupper((unsigned char)w[0]), w));
    else if (i == 1) arr_len_say(val, w, sizeof w), say("%s", w);
    else {
        const fd_clip *k = &m_tclips(&P, rowh(row))[val % FD_NCA];
        if (k->name[0]) snprintf(v, sizeof v, "%.11s", k->name);
        else snprintf(v, sizeof v, val >= FD_NC ? "OWN CLIP" : "CLIP %d", val + 1);
        arr_name_say(v, w, sizeof w), say("%s", w);
    }
    return 1;
}

/* ------------------------------------------------------------------ Shift + a press with an item chosen: all it can do (answer 5): ITS NOTES, DUPLICATE, SPLIT (at the
 * playhead), MAKE IT ITS OWN or LINK IT TO ITS CLIP AGAIN, RENAME. COPY and DELETE are Copy and Delete held with a press */
enum { AI_NOTES, AI_DUP, AI_SPLIT, AI_OWN, AI_LINK, AI_NAME, AI_LANES, AI_TAKE, AI_BACK, AI_ADD, AI_CUT, AI_RENDER, AI_TIME, AI_N };     /* (from AI_LANES on, the song's: nothing chosen, 623) */
static int ai_rows(uint8_t *r)
{
    const int row = C.ai_row, it = C.ai_item ? item_idx(row, C.ai_at) : -1;
    int n = 0;
    if (!C.ai_item) {
        r[n++] = AI_LANES, r[n++] = AI_TAKE, r[n++] = AI_BACK, r[n++] = AI_ADD, r[n++] = AI_CUT, r[n++] = AI_RENDER, r[n++] = AI_TIME;
        return n;
    }
    if (it < 0)
        return 0;
    r[n++] = AI_NOTES, r[n++] = AI_DUP, r[n++] = AI_SPLIT;
    {
        const fd_tline *tl = c_arr_tl(row);
        const int c = tl->arr[it].clip;
        if (c < FD_NC) r[n++] = AI_OWN;
        else if (m_tclips(&P, rowh(row))[c % FD_NCA].src != 255) r[n++] = AI_LINK;     /* (none once its session clip is gone, as the page: the engine refuses it) */
    }
    r[n++] = AI_NAME;
    return n;
}
static void song_press(int what)                                /* the song's list: nothing chosen (623) */
{
    int i, k;
    char t[16];
    if (what == AI_TIME) {                                        /* a choice: it turns where it stands, and the list stays (610) */
        if (cmd(FC_TIME_SHOW, -1, -1, !P.tsec, 0, 0, 0))
            say(P.tsec ? "Time, seconds" : "Time, beats");
        return;
    }
    C.ov = OV_NONE;
    if (what == AI_ADD || what == AI_CUT) {                       /* over the loop's bars, on every row: one step of undo (614, decided 16). After a cut Loop's click
                                                                     * brings the loop back over the same bars (C.arr_lpa, kept while it is off) */
        char a[16], w[48];
        const int n16 = (int)P.loop_n;
        const int at = (int)P.loop_a;
        char b[32], p[24];
        arrm_quiet(), arrm_was();
        if (cmd(FC_ARR_BARS, -1, -1, what == AI_CUT, 0, 0, 0)) {
            arr_len_card(n16, a, sizeof a), arr_len_say(n16, w, sizeof w), arr_spot(at, p, sizeof p);
            snprintf(b, sizeof b, "%s %s", what == AI_CUT ? "CUT" : "ADDED", a);
            arri_none();                                          /* (what was chosen is named by its place, and the places moved) */
            arrm_dash(at);
            if (what == AI_ADD) arrm_dash(at + n16);
            arrm_slide(at, what == AI_CUT ? -n16 : n16, 0x7ff);
            arrm_show(b, p);
            say("%s %s", what == AI_CUT ? "Cut" : "Added", w);
        }
        return;
    }
    if (what == AI_RENDER)
        arrn_open();
    else if (what == AI_LANES)
        arrl_open();
    else if (what == AI_TAKE) {                                   /* every item that starts in the loop, on all eleven rows */
        if (!P.loop_n) {
            arr_strip("NO LOOP YET", "");
            say("The loop is off. Set it over the bars to take");
            return;
        }
        sel_none();
        for (i = 0; i < FD_NT + 3; i++) {
            const fd_tline *tl = c_arr_tl(i);
            for (k = 0; k < tl->na; k++)
                if (tl->arr[k].at >= P.loop_a && tl->arr[k].at < P.loop_a + P.loop_n)
                    sel_toggle(i, (int)tl->arr[k].at);
        }
        C.ln_on = 0;
        chosen_said();
        arrm_quiet(), snprintf(t, sizeof t, C.arr_nsel == 1 ? "1 CLIP" : "%d CLIPS", C.arr_nsel), arr_strip("CHOSEN", t);
    } else if (what == AI_BACK && cmd(FC_ARR_BACK, -1, -1, 0, 0, 0, 0)) {
        arrm_quiet(), arr_strip("ALL TRACKS", "ARRANGE");
        say("Every track plays the arrangement");
    }
}
int arri_list_n(void) { uint8_t r[8]; return ai_rows(r); }
void arri_list_item(int i, char *out, int cap)
{
    static const char *const W[AI_N] = { "ITS NOTES", "DUPLICATE", "SPLIT", "MAKE IT ITS OWN", "RELINK CLIP", "RENAME", "LANES", "TAKE LOOP", "ALL BACK", "ADD BARS", "CUT BARS", "RENDER", "TIME" };
    uint8_t r[8];
    const int n = ai_rows(r);
    snprintf(out, (size_t)cap, "%s", i >= 0 && i < n ? W[r[i]] : "");
}
void arri_list_press(void)
{
    uint8_t r[8];
    const int n = ai_rows(r), row = C.ai_row, at = C.ai_at, it = C.ai_item ? item_idx(row, at) : -1;
    const fd_tline *tl = c_arr_tl(row);
    char nm[16], w[16], p[40];
    if (!C.ai_item && C.ov_sel >= 0 && C.ov_sel < n) {
        song_press(r[C.ov_sel]);
        return;
    }
    if (C.ov_sel < 0 || C.ov_sel >= n || it < 0)
        return;
    c_arr_name(row, it, nm, sizeof nm), arr_name_say(nm, w, sizeof w);
    switch (r[C.ov_sel]) {
    case AI_NOTES:
        C.ov = OV_NONE;
        arri_notes(row, at);
        break;
    case AI_DUP:
        C.ov = OV_NONE;
        arrm_quiet(), arrm_was();
        if (arrcmd(FC_ARR_EDIT, rowh(row), at, 4, 0, 0, -1, 0, 0)) {
            arrm_diff(0), arrm_show("DUPLICATED", nm);
            say("%s duplicated after itself", w);
        }
        break;
    case AI_SPLIT:                                                /* at the playhead, as the page's Cmd+E */
        C.ov = OV_NONE;
        if (Q.apos <= at || Q.apos >= (int)(tl->arr[it].at + tl->arr[it].len)) {
            say("The playhead is not inside this item");
            break;
        }
        if (arrcmd(FC_ARR_EDIT, rowh(row), at, 3, Q.apos, 0, -1, 0, 0)) {
            arr_place_say(Q.apos, p, sizeof p);
            split_show(row, Q.apos);
            say("%s split at %s", w, p);
        }
        break;
    case AI_OWN:
        C.ov = OV_NONE;
        arrm_quiet(), arrm_was();
        if (arrcmd(FC_ARR_EDIT, rowh(row), at, 6, 0, 0, -1, 0, 0)) {
            arrm_diff(0), arrm_show("ITS OWN", nm);
            say("%s has a clip of its own now", w);
        }
        break;
    case AI_LINK:
        C.ov = OV_NONE;
        arrm_quiet(), arrm_was();
        if (arrcmd(FC_ARR_EDIT, rowh(row), at, 7, 0, 0, -1, 0, 0)) {
            arrm_diff(0), arrm_show("LINKED", nm);
            say("%s is linked to its session clip again", w);
        }
        break;
    case AI_NAME:                                                 /* written with the wheel, as a track's name */
        ov_open(OV_NAME);
        snprintf(C.nm, sizeof C.nm, "%.11s", m_tclips(&P, rowh(row))[tl->arr[it].clip % FD_NCA].name);
        C.nm_ch = 0, C.nm_for = NM_CLIP;
        C.nm_pos = (uint8_t)strlen(C.nm), C.nm_edit = C.nm_ok = C.nm_hn = C.nm_hi = C.nm_strip = 0;
        C.arr_nmrow = row, C.arr_nmclip = tl->arr[it].clip;
        say("Name of %s. The wheel moves along it, a press opens a letter for the wheel, and knob 1 changes the letter. The pads type, Delete takes a letter away, knob 8 makes a name up. Capture keeps the name, Back leaves", w);
        break;
    }
}

/* Shift + a step in the arranger: 1, 2, 3, 5, 6 and 12 as today (0: today's code does them); 15 the chosen item again after itself; 14,
 * a new empty clip at the playhead; the other eight say their job and where it is (answer 6) */
int arri_shift_step(int i)
{
    static const char *const JOB[16] = { 0, 0, 0, "Track type", 0, 0, "Change device", "Pad layout", "Scale", "Pad functions", "Device power", 0, "Tools", 0, 0, "Clip tools" };
    ak_send();
    if (i == 14) {
        const int row = C.arr_nsel ? C.arr_sel[0].row : 0, at = C.arr_nsel ? C.arr_sel[0].at : 0;
        char nm[16], w[16];
        if (C.arr_nsel != 1) {
            say("Nothing chosen to duplicate");
            return 1;
        }
        item_name(row, at, nm, sizeof nm), arr_name_say(nm, w, sizeof w);
        arrm_quiet(), arrm_was();
        if (arrcmd(FC_ARR_EDIT, rowh(row), at, 4, 0, 0, -1, 0, 0)) {
            arrm_diff(0), arrm_show("DUPLICATED", nm);
            say("%s duplicated after itself", w);
        }
        return 1;
    }
    if (i == 13) {                                                /* a new empty clip, a bar, at the playhead on the chosen row (613) */
        const int at = Q.apos / step16() * step16();              /* (the step the playhead is in, not between steps: decided 21, 677) */
        if (arrcmd(FC_ARR_NEW, rowh(c_arr_row()), at, 16, 0, 0, -1, 0, 0))
            new_laid(c_arr_row(), at);
        return 1;
    }
    if (JOB[i]) {
        say("%s: in Note Mode, not in the arranger", JOB[i]);
        return 1;
    }
    return 0;
}
void arri_list_say(void)                                        /* a row as the wheel comes to it: "Add bars, 4"; "Time, seconds"; else its name */
{
    char b[32], w[32];
    uint8_t r[8];
    const int n = ai_rows(r), what = C.ov_sel >= 0 && C.ov_sel < n ? r[C.ov_sel] : -1;
    arri_list_item(C.ov_sel, b, sizeof b), arr_name_say(b, w, sizeof w);
    if (what == AI_RENDER && P.loop_n) {                          /* "Render, bars 17 to 24, to an audio track" (805) */
        char p[64];
        arr_bars_say((int)P.loop_a, (int)P.loop_n, p, sizeof p);
        say("Render, %s, to an audio track", p);
    } else if (what == AI_RENDER) say("Render. The loop is off");
    else if (what == AI_LINK) say("Link it to its clip again");        /* (shorter on the screen alone: decided 23, 670) */
    else if (what == AI_TIME) say(P.tsec ? "Time, seconds" : "Time, beats");
    else if ((what == AI_ADD || what == AI_CUT) && P.loop_n && P.loop_n % 16 == 0) say("%s, %d", w, (int)P.loop_n / 16);
    else say("%s", w);
}
int arri_song_list(void) { return C.ov == OV_ARRI && !C.ai_item; }
int arri_list_bars(void)                                        /* the song's list on ADD BARS: 1, on CUT BARS: -1, with a loop for them; else 0 (the lights show it: 803) */
{
    uint8_t r[8];
    const int n = arri_song_list() && P.loop_n ? ai_rows(r) : 0;
    return C.ov_sel >= n ? 0 : r[C.ov_sel] == AI_ADD ? 1 : r[C.ov_sel] == AI_CUT ? -1 : 0;
}
int arri_list_opens(int i)                                      /* a row that leads further (LANES, RENDER) */
{
    uint8_t r[8];
    const int n = !C.ai_item ? ai_rows(r) : 0;
    return i >= 0 && i < n && (r[i] == AI_LANES || r[i] == AI_RENDER);
}
int arri_list_render(void)
{
    uint8_t r[8];
    const int n = ai_rows(r);
    int i;
    for (i = 0; i < n && r[i] != AI_RENDER; i++)
        ;
    return i < n ? i : 0;
}
int arri_list_time(int i)                                       /* that row is TIME, a choice: its name small, its value large */
{
    uint8_t r[8];
    const int n = ai_rows(r);
    return i >= 0 && i < n && r[i] == AI_TIME;
}
