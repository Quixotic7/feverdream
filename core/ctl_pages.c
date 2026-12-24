/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* The control layer (core/ctl_core.c), its part: the page list on a held Capture, the loop, steps in Note Mode.
 * What the parts share is in core/ctl_int.h */
#include "ctl_int.h"
#include "brackish.h"

/* ------------------------------------------------------------------ the page list on a held Capture */
/* docs/mockups/move-screen 22 to 26 (docs/M0-AUDIT.md 214). The top row of pads is eight fixed places: MACROS, SEQ, the sound, four
 * effects, MIX; SEQ's goes on through the MIDI effects and MIX's through the modulators. The lower three are the marked
 * device's pages. Nothing is chosen until Capture is let go, or, pinned, until a page is pressed */
int c_pl_npage(int t, int dv) { int n; return dv == DV_MACS ? (c_mac_page(t, &n), n) : c_dev_at(t, dv)->npage; }
static int pl_has(int t, int dv)                        /* on the track, and with something to go to */
{
    int ch[NCHAIN], n = c_chain(t, ch), i;
    if (dv == DV_ADD || dv == DV_MADD || dv == DV_MODADD)
        return 0;
    for (i = 0; i < n && ch[i] != dv; i++)
        ;
    return i < n && (c_pl_npage(t, dv) > 0 || c_dev_at(t, dv)->front);
}
static int pl_row_of(int dv) { return dv == DV_MACS ? 0 : dv == DV_SEQ || DV_MFX_SLOT(dv) >= 0 ? 1 : dv == DV_SOUND ? 2 : DV_INS_SLOT(dv) >= 0 ? 3 + DV_INS_SLOT(dv) : 7; }
int c_pl_pinned(void) { return C.ov == OV_PAGES && C.pl_pin; }
int c_pl_row(void) { return pl_row_of(C.pl_dv); }
int c_pl_place(int i)
{
    const int dv = i == 0 ? DV_MACS : i == 1 ? DV_SEQ : i == 2 ? DV_SOUND : i < 7 ? DV_OF_SLOT(i - 3) : DV_MIX;
    return i == c_pl_row() ? C.pl_dv : pl_has(C.pl_t, dv) ? dv : -1;
}
static int pl_left_on(int t, int dv)                    /* the page a device was last left on */
{
    const int n = c_pl_npage(t, dv);
    return dv == DV_MACS ? c_mac_page(t, 0) : clampi(C.page[t][dv], c_dev_at(t, dv)->front ? -1 : 0, n > 0 ? n - 1 : 0);
}
/* a page's name aloud: "MOD 1-2" as "Mod 1 to 2"; what is spelled out stays in capitals */
static const char *pname_say(const char *p, char *o, int cap);
static const char *pl_page_say(int t, int dv, int pg, char *o, int cap) { return pname_say(c_pl_name(t, dv, pg), o, cap); }
static const char *pname_say(const char *p, char *o, int cap)
{
    int n = 0;
    while (*p && n < cap - 6) {
        int w = 0, i;
        while (p[w] && p[w] != ' ' && p[w] != '-')
            w++;
        for (i = 0; i < w && n < cap - 6; i++)
            o[n++] = (char)(i && !((w == 3 && (!strncmp(p, "LFO", 3) || !strncmp(p, "DCO", 3))) || (w == 4 && !strncmp(p, "LFOS", 4) && i < 3) || (w == 2 && !strncmp(p, "FX", 2))) ? tolower((unsigned char)p[i]) : p[i]);
        p += w;
        if (*p == '-')
            memcpy(o + n, " to ", 4), n += 4, p++;
        else if (*p)
            o[n++] = *p++;
    }
    o[n] = 0;
    return o;
}
static void pl_say(int opened)                          /* the marked device whole: which of how many where a place holds several, the page and its name */
{
    const int t = C.pl_t, dv = C.pl_dv;
    char b[40], w[40] = "", nm[32];
    if (DV_MFX_SLOT(dv) >= 0) snprintf(w, sizeof w, ", MIDI effect %d of %d", DV_MFX_SLOT(dv) + 1, m_mfx_n(&P.t[t]));
    else if (DV_MOD_SLOT(dv) >= 0) snprintf(w, sizeof w, ", modulator %d of %d", DV_MOD_SLOT(dv) + 1, m_mod_n(&P.t[t]));
    if (C.pl_pg < 0) snprintf(b, sizeof b, "front");
    else snprintf(b, sizeof b, "page %d of %d, %s", C.pl_pg + 1, c_pl_npage(t, dv), pl_page_say(t, dv, C.pl_pg, nm, sizeof nm));
    say("%s%s%s, %s", opened ? "Pages. " : "", dev_say_at(t, dv), w, b);
}
static void pl_there(void);
static void pl_mark(int dv, int pg)
{
    const int other = dv != C.pl_dv;
    char nm[32];
    C.pl_dv = dv, C.pl_pg = pg, C.pl_moved = 1, C.pl_at = C.now;
    if (C.pl_pin)                                       /* pinned: there at once, and the list stays (docs/mockups/move-screen 23) */
        pl_there();
    if (other || pg < 0) pl_say(0);
    else say("Page %d, %s", pg + 1, pl_page_say(C.pl_t, dv, pg, nm, sizeof nm));
}
static int pl_open(void)                                /* the hold's end: on the device and the page that are in front */
{
    const int t = C.trk;
    int ch[NCHAIN], n = c_chain(t, ch), i, at = 0;
    for (i = 0; i < n; i++)
        if (ch[i] == C.dev[t])
            at = i;
    for (i = at; i >= 0 && !pl_has(t, ch[i]); i--)      /* (a + is no device: the one before it) */
        ;
    for (; i >= 0 ? 0 : at < n; at++)
        if (pl_has(t, ch[at]))
            i = at;
    if (i < 0)
        return 0;
    C.ov = OV_PAGES, C.ov_sel = 0, C.ov_n = 1, C.ov_step = -1, C.ov_edit = 0, C.ov_open_t = C.now;
    C.toast_until = C.belt_until = 0, C.pop = POP_NONE;
    C.pl_t = t, C.pl_dv = ch[i], C.pl_pg = C.indev[t] || ch[i] == DV_MACS ? pl_left_on(t, ch[i]) : 0, C.pl_moved = C.pl_pin = 0, C.pl_at = C.now;
    if (c_pl_npage(t, C.pl_dv) < 1)
        C.pl_pg = -1;
    pl_say(1);
    return 1;
}
static void pl_there(void)                              /* the device and the page marked are the ones in front */
{
    const int t = C.pl_t;
    C.trig_view = C.pads_view = C.tset = C.mapv = C.loop_latch = 0;
    C.dev[t] = C.pl_dv, C.page[t][C.pl_dv] = C.pl_pg, C.indev[t] = C.pl_dv != DV_MACS;
    C.belt_until = 0;
}
void pl_close(void)                              /* pinned: a second click of the wheel, Back or Capture. Each press has gone there already */
{
    C.ov = OV_NONE, C.pl_pin = 0;
    say_view();
}
static void mx_go(void);
static void sv_go(void);
void press(btn *b);
static void sv_pad(int pad);
static void sv_turn(int d);
void pl_go(void)                                 /* there; and where the mark was never moved, nothing has changed */
{
    if (C.pl_mix == 2) {
        sv_go();
        return;
    }
    if (C.pl_mix) {
        mx_go();
        return;
    }
    C.ov = OV_NONE;
    if (C.pl_moved) {
        C.trig_view = C.pads_view = C.tset = C.mapv = C.loop_latch = 0;
        pl_there();
        C.pstrip_until = C.now + 600u, C.pname_until = C.now + 700u, C.schead_until = C.now + 1500u;
    }
    say_view();
}
static void mx_pad(int pad);
void pl_pad(int pad)
{
    if (C.pl_mix == 2) {
        sv_pad(pad);
        return;
    }
    if (C.pl_mix) {
        mx_pad(pad);
        return;
    }
    const int t = C.pl_t, col = pad % 8, r = pad / 8;
    if (r == 3) {                                       /* a device's place */
        const int dv = c_pl_place(col);
        if (dv < 0)
            return;
        if (col != c_pl_row()) {
            pl_mark(dv, pl_left_on(t, dv));
            return;
        }
        if (col == 1 || col == 7) {                     /* again: the next that the place goes through, and round */
            const int n = col == 1 ? (P.t[t].type == TY_AUDIO ? 0 : m_mfx_n(&P.t[t])) : m_mod_n(&P.t[t]), was = col == 1 ? DV_MFX_SLOT(dv) : DV_MOD_SLOT(dv);
            const int to = was + 1 >= n ? (col == 1 ? DV_SEQ : DV_MIX) : (col == 1 ? DV_MFX1 : DV_MOD1) + was + 1;
            if (n > 0 && pl_has(t, to))
                pl_mark(to, pl_left_on(t, to));
        } else if (c_dev_at(t, dv)->front)              /* again: its front */
            pl_mark(dv, -1);
        return;
    }
    if ((2 - r) * 8 + col < c_pl_npage(t, C.pl_dv)) {
        pl_mark(C.pl_dv, (2 - r) * 8 + col);
    }
}
static void mx_turn(int d);
void pl_turn(int d)
{
    if (C.pl_mix == 2) {
        sv_turn(d);
        return;
    }
    if (C.pl_mix) {
        mx_turn(d);
        return;
    }
    {   /* device by device along the chain, each MIDI effect and modulator in turn, no wrap; the pads choose pages (the owner,
         * docs/mockups/move-screen 32; it replaces part 23's wheel). Each lands on the page it was left on */
        int ch[NCHAIN], n = c_chain(C.pl_t, ch), i, at = -1, to, k;
        for (i = 0; i < n; i++)
            if (ch[i] == C.pl_dv)
                at = i;
        for (k = d < 0 ? -d : d, to = at; at >= 0 && k > 0; k--) {     /* (a click a device) */
            int nx;
            for (nx = to + (d > 0 ? 1 : -1); nx >= 0 && nx < n && !pl_has(C.pl_t, ch[nx]); nx += d > 0 ? 1 : -1)
                ;
            if (nx < 0 || nx >= n)
                break;
            to = nx;
        }
        if (at >= 0 && to != at)
            pl_mark(ch[to], pl_left_on(C.pl_t, ch[to]));
    }
}
static void pl_press(void)                              /* the wheel: pinned; pinned already, there */
{
    if (C.pl_pin) {
        pl_close();
        return;
    }
    C.pl_pin = 1;
    say("Pages pinned");
}
/* The mixer's nine pages on a held Capture (docs/mockups/move-screen 29; docs/M0-AUDIT.md 218): top row TRACK 1 to MASTER 8,
 * the second row's first pad CLIP, the third row a marked return's own pages. The mark, going and the pin as part 23 */
const char *sx_name(int s);
void sx_page_say(int s);
/* a strip marked in the mixer's list (227): its chain on the second row of pads, the marked effect's pages on the third */
static int mx_strip(void) { return C.pl_dv >= SP_RA && C.pl_dv <= SP_MASTER ? C.pl_dv - SP_RA : -1; }
int c_mx_strip(void) { return mx_strip(); }
int c_mx_npage(void)                                    /* the marked strip's marked effect's pages; 0 on MIX */
{
    const int st = mx_strip();
    return st >= 0 && sxb_ok(st, C.pl_sx) ? sxb_dev(st, C.pl_sx)->npage : 0;
}
int c_mx_rpages(int bus) { (void)bus; return c_mx_npage(); }
static int mx_bus(void) { return C.pl_dv == SP_RA || C.pl_dv == SP_RB ? C.pl_dv - SP_RA : -1; }
static void mx_word(int opened)
{
    const int sp = C.pl_dv, st = mx_strip();
    char b[16];
    int i;
    snprintf(b, sizeof b, "%s", SP_NAME[sp % SP_N]);
    for (i = 1; b[i]; i++)                              /* LEVEL as Level, SEND A as Send A */
        if (b[i - 1] != ' ')
            b[i] = (char)tolower((unsigned char)b[i]);
    if (st >= 0 && sxb_ok(st, C.pl_sx))        /* "Return A, Delay, 2 of 3" */
        { int at2; const int of2 = c_sx_count(st, C.pl_sx, &at2);
          say("%s%s, %s, %d of %d", opened ? "Mixer pages. " : "", sx_name(st), sxb_dev(st, C.pl_sx)->say, at2, of2); }     /* (its place among its devices: 243, 248) */
    else if (mx_bus() >= 0) say("%sReturn %c, %s, page %d", opened ? "Mixer pages. " : "", 'A' + mx_bus(), m_return_dev(&P, mx_bus())->say, sp);
    else say("%s%s, page %d", opened ? "Mixer pages. " : "", b, sp);
}
static void mx_there(void)
{
    const int st = mx_strip();
    C.spg = C.pl_dv, C.sbelt_until = 0;
    if (st >= 0) {                                      /* a strip: on MIX at its page, or in the marked effect's pages */
        C.sxsel[st] = C.pl_sx, C.sxin[st] = C.pl_sx >= 1 ? 2 : 0;
        if (C.pl_sx >= 1 && C.pl_pg >= 0)
            *sxb_pg(st, C.pl_sx) = (uint8_t)C.pl_pg;
    }
}
static void mx_mark(int sp, int pg)
{
    const int same = sp == C.pl_dv, st = sp >= SP_RA && sp <= SP_MASTER ? sp - SP_RA : -1;
    if (!same && st >= 0)                               /* another strip: on MIX */
        C.pl_sx = 0;
    C.pl_dv = sp, C.pl_pg = pg, C.pl_moved = 1, C.pl_at = C.now;
    if (C.pl_pin)
        mx_there();
    if (same && st >= 0 && C.pl_sx >= 1 && pg >= 0) {   /* an effect's own page: "Return A, Delay, page 1 of 2, Main" */
        const fd_dev *d = sxb_dev(st, C.pl_sx);
        char nm[32];
        say("%s, %s, page %d of %d, %s", sx_name(st), d->say, pg + 1, d->npage, pname_say(pg < d->npage ? d->page[pg].name : "", nm, sizeof nm));
    } else
        mx_word(0);
}
static int mx_left_on(int sp) { (void)sp; return -1; }
static void mx_open(void)
{
    const int st = c_sx_strip();
    C.ov = OV_PAGES, C.ov_sel = 0, C.ov_n = 1, C.ov_step = -1, C.ov_edit = 0, C.ov_open_t = C.now;
    C.toast_until = C.sbelt_until = 0, C.pop = POP_NONE;
    C.pl_mix = 1, C.pl_t = C.trk, C.pl_dv = C.spg == SP_CLIP ? SP_TRACK : C.spg, C.pl_moved = C.pl_pin = 0, C.pl_at = C.now;
    C.pl_sx = st >= 0 && C.sxin[st] == 2 ? C.sxsel[st] : 0;     /* on a strip: the effect whose pages are up, or MIX */
    C.pl_pg = st >= 0 && C.pl_sx >= 1 ? *sxb_pg(st, C.pl_sx) : -1;
    mx_word(1);
}
static void mx_go(void)
{
    const int st = mx_strip();
    C.ov = OV_NONE;
    if (!C.pl_moved) {
        say_view();
        return;
    }
    mx_there();
    C.sbelt_until = C.now + 1100u;                      /* the belt, on the page now in front, as the wheel leaves it */
    if (st >= 0 && C.pl_sx >= 1) {
        const fd_dev *d = sxb_dev(st, C.pl_sx);
        const int pg = *sxb_pg(st, C.pl_sx) < d->npage ? *sxb_pg(st, C.pl_sx) : 0;
        C.sbelt_until = 0;
        say("%s, %s, %s, page %d of %d", sx_name(st), d->say, d->npage ? d->page[pg].name : "", pg + 1, d->npage);
    } else if (st >= 0) sx_page_say(st);
    else say("%s", SP_NAME[C.spg]);
}
static void mx_pad(int pad)
{
    const int col = pad % 8, r = pad / 8, st = mx_strip();
    if (r == 3)
        mx_mark(col + 1, mx_left_on(col + 1));
    else if (r == 2 && st >= 0 && col < c_sx_pl_n(st)) {     /* the strip's chain: its effects, then MIX (241), each on the page it was left on */
        const int box = c_sx_pl_box(st, col);
        C.pl_sx = box, C.pl_pg = box >= 1 ? *sxb_pg(st, box) : -1, C.pl_moved = 1, C.pl_at = C.now;
        if (C.pl_pin)
            mx_there();
        mx_word(0);
    } else if (r == 1 && st >= 0 && col < c_mx_npage())        /* the marked effect's pages */
        mx_mark(C.pl_dv, col);
}
static void mx_turn(int d)
{
    const int to = clampi(C.pl_dv + d, SP_TRACK, SP_N - 1);     /* the eight numbered pages: CLIP is not in the list (the owner, docs/M0-AUDIT.md 225) */
    if (to != C.pl_dv)
        mx_mark(to, mx_left_on(to));
}
/* The strip view's page list (34 D): the top row is the strip's chain, MIX then its effects; the lower three the marked
 * box's pages. The mark, going and the pin as a track's (part 23); the wheel walks the boxes (part 32) */
int c_sv_npage(void)
{
    const int st = C.strk;
    return C.pl_sx == 0 ? 1 : sxb_ok(st, C.pl_sx) ? sxb_dev(st, C.pl_sx)->npage : 0;
}
static const char *sv_pname(int box, int pg)
{
    const fd_dev *d = box == 0 ? 0 : sxb_dev(C.strk, box);
    return !d ? "MIX" : pg >= 0 && pg < d->npage ? d->page[pg].name : "";
}
static void sv_say(int opened, int whole)
{
    const int st = C.strk, box = C.pl_sx;
    char nm[32];
    pname_say(sv_pname(box, C.pl_pg), nm, sizeof nm);
    if (box == 0) say("%s%s, Mix", opened ? "Pages. " : "", sx_name(st));
    else if (whole) say("%s%s, %s, page %d of %d, %s", opened ? "Pages. " : "", sx_name(st), sxb_dev(st, box)->say, C.pl_pg + 1, c_sv_npage(), nm);
    else say("Page %d, %s", C.pl_pg + 1, nm);
}
static void sv_there(void)
{
    const int st = C.strk;
    C.sxsel[st] = C.pl_sx, C.sxin[st] = C.pl_sx >= 1 ? 2 : 1;
    if (C.pl_sx >= 1)
        *sxb_pg(st, C.pl_sx) = (uint8_t)(C.pl_pg < 0 ? 0 : C.pl_pg);
}
static void sv_mark(int box, int pg)
{
    const int other = box != C.pl_sx;
    C.pl_sx = box, C.pl_pg = pg, C.pl_moved = 1, C.pl_at = C.now;
    if (C.pl_pin)
        sv_there();
    sv_say(0, other);
}
static void sv_open(void)
{
    const int st = C.strk;
    C.ov = OV_PAGES, C.ov_sel = 0, C.ov_n = 1, C.ov_step = -1, C.ov_edit = 0, C.ov_open_t = C.now;
    C.toast_until = 0, C.pop = POP_NONE;
    C.pl_mix = 2, C.pl_t = C.trk, C.pl_moved = C.pl_pin = 0, C.pl_at = C.now;
    C.pl_sx = sxb_ok(st, C.sxsel[st]) || C.sxsel[st] == 0 ? C.sxsel[st] : 0;
    C.pl_pg = C.pl_sx >= 1 ? *sxb_pg(st, C.pl_sx) : 0;
    sv_say(1, 1);
}
static void sv_pad(int pad)
{
    const int col = pad % 8, r = pad / 8;
    if (r == 3) {
        if (col < c_sx_pl_n(C.strk)) {                  /* (MACROS, SEQ, its effects, MIX, its modulators: 243, 248) */
            const int box = c_sx_pl_box(C.strk, col);  /* (its effects, then MIX: 241) */
            sv_mark(box, box >= 1 ? *sxb_pg(C.strk, box) : 0);
        }
    } else if ((2 - r) * 8 + col < c_sv_npage())
        sv_mark(C.pl_sx, (2 - r) * 8 + col);
}
static void sv_turn(int d)
{
    const int at = c_sx_pl_col(C.strk, C.pl_sx), to = clampi(at + d, 0, c_sx_pl_n(C.strk) - 1), box = c_sx_pl_box(C.strk, to);
    if (to != at)
        sv_mark(box, box >= 1 ? *sxb_pg(C.strk, box) : 0);
}
static void sv_go(void)
{
    C.ov = OV_NONE;
    if (C.pl_moved)
        sv_there();
    say_view();
}
void pl_tick(void)
{
    if (C.capb.down && !C.capb.held && !C.capb.used && C.now - C.capb.t >= FD_HOLD_MS) {
        C.capb.held = 1;
        if (c_sview() && !C.ov)
            sv_open();
        else if (C.mode == MODE_NOTE && !C.mixer && !C.ov && !C.sampling && !C.grab)
            C.pl_mix = 0, pl_open();
        else if ((C.mode == MODE_SESSION || C.mixer) && !C.ov && !C.sampling && !C.grab)
            mx_open();
    }
    if (C.ov != OV_PAGES)
        return;
    if (C.pl_mix == 2) {                                /* (the strip view's: closed if it was left) */
        if (!c_sview())
            C.ov = OV_NONE;
        return;
    }
    if (C.pl_mix) {                                     /* (the mixer's: closed if Session Mode or the mixer was left) */
        if (C.mode != MODE_SESSION && !C.mixer)
            C.ov = OV_NONE;
        return;
    }
    if (C.trk != C.pl_t || C.mode != MODE_NOTE || C.mixer) {      /* (a page beside the Move chose another track) */
        C.ov = OV_NONE;
        return;
    }
    if (!pl_has(C.pl_t, C.pl_dv))                       /* .. or took the marked device away */
        C.pl_dv = c_pl_row() == 7 ? DV_MIX : DV_SEQ, C.pl_pg = pl_left_on(C.pl_t, C.pl_dv);
    else if (C.pl_pg >= c_pl_npage(C.pl_t, C.pl_dv))
        C.pl_pg = c_pl_npage(C.pl_t, C.pl_dv) - 1;
}

void ov_press(void)
{
    const fd_track *t = T();
    if (C.ov == OV_ARRI) {                              /* an arranger item's list (622) */
        arri_list_press();
        return;
    }
    if (C.ov == OV_PAGES) {
        pl_press();
        return;
    }
    switch (C.ov) {
    case OV_PROJ: {
        /* A press on a project opens it: the one being left is saved first, so nothing is asked. NEW makes an empty one
         * and opens it; SAVE COPY keeps a copy of the open one beside it and stays. Delete + a press forgets the one
         * under the wheel, asked twice, and never the open one. None of it while a recording is under way */
        const int i = C.ov_sel, forget = C.del.down != 0;
        char b[48];
        if (rc_get()->state != RC_IDLE) {
            toast("NOT DONE", "");
            say("A recording is under way: end it first");
            return;
        }
        if (i >= C.nbrowse) {
            if (forget)
                return;
            C.proj_ask = i == C.nbrowse ? PROJ_NEW : PROJ_COPY, C.proj_name[0] = 0;
            C.ov = OV_NONE;
            return;
        }
        proj_show(C.browse[i], b, sizeof b);
        if (!strcmp(C.browse[i], st_project_name())) {
            if (forget) {
                toast("IT IS OPEN", "");
                say("%s is the open project and cannot be forgotten. Open another first", b);
            } else {
                C.ov = OV_NONE;
                msg("ALREADY", "OPEN");
            }
            return;
        }
        if (forget && !(C.sure == 1 + i && C.now < C.sure_until)) {
            C.sure = 1 + i, C.sure_until = C.now + 4000u;
            toast("FORGET IT?", "PRESS: YES");
            say("Forget the project %s for good, with the sounds it stores? Press again", b);
            return;
        }
        C.sure = 0;
        snprintf(C.proj_name, sizeof C.proj_name, "%s", C.browse[i]);
        C.proj_ask = forget ? PROJ_FORGET : PROJ_OPEN;
        C.ov = OV_NONE;
        return;
    }
    case OV_PMENU: {
        const int what = C.ov_sel - 1;
        if (C.ov_sel == 0) {                            /* its name: said */
            ov_say();
            return;
        }
        if (C.ov_sel == 8) {                            /* its colour: the next, and round */
            cmd(FC_PROJECT_COLOUR, -1, -1, (P.col + 1) & 15, 0, 0, 0);
            ov_say();
            return;
        }
        if (rc_get()->state != RC_IDLE) {
            toast("NOT DONE", "");
            say("A recording is under way: end it first");
            return;
        }
        if (what == 5) {                                /* LOAD: the projects there are */
            const int step = C.ov_step;
            ov_open(OV_PROJ);
            C.ov_step = step;
            return;
        }
        if (what == 2 || what == 3) {                   /* SAVE AS, RENAME: a name, written with the wheel. It begins as the project's own */
            const int step = C.ov_step;
            char b[48];
            proj_show(st_project_name(), b, sizeof b);
            ov_open(OV_NAME);
            C.ov_step = step;
            snprintf(C.nm, sizeof C.nm, "%.10s", b), C.nm_ch = 0, C.nm_for = (uint8_t)(what == 2 ? PROJ_SAVEAS : PROJ_RENAME);
            C.nm_pos = (uint8_t)strlen(C.nm), C.nm_edit = C.nm_ok = C.nm_hn = C.nm_hi = C.nm_strip = 0;
            say("%s. Name: %s. The wheel moves along it, a press opens a letter for the wheel, and knob 1 changes the letter. The pads type, Delete takes a letter away, knob 8 makes a name up. Capture keeps the name, Back leaves", what == 2 ? "Save as" : "Rename", C.nm);
            return;
        }
        C.proj_ask = what == 0 ? PROJ_SAVE : what == 1 ? PROJ_INCR : what == 6 ? PROJ_COPY : PROJ_NEW, C.proj_name[0] = 0;
        C.ov = OV_NONE;
        return;
    }
    case OV_NAME:                                       /* the tick chosen: kept. Else the mark's letter opens for the wheel, and closes */
        if (C.nm_ok) {
            name_done();
            return;
        }
        C.nm_edit = !C.nm_edit, C.nm_strip = C.nm_edit;
        if (C.nm_edit) say("Turn the wheel for the letter");
        else name_say();
        return;
    case OV_PADFN:                                      /* a choice changes where it stands; the level's row opens for the wheel, and closes */
        if (C.ov_sel == 0) C.pf_fixed = !C.pf_fixed;
        else if (C.ov_sel == 1) C.ov_edit = !C.ov_edit;
        else if (C.ov_sel == 2) C.pf_curve = (C.pf_curve + 1) % 3;
        else C.pf_sens = (C.pf_sens + 1) % 3;
        if (C.ov_sel == 1) say(C.ov_edit ? "Fixed velocity: %d. Turn the wheel" : "Fixed velocity: %d, kept", C.pf_level);
        else padfn_say(C.ov_sel);
        return;
    case OV_LAYOUT: {                                   /* it is the track's already, since the wheel came to it: kept */
        char b[24];
        c_ov_item(C.ov_sel, b, sizeof b);
        lay_keep();
        C.ov = OV_NONE;
        msg("PADS", b);
        return;
    }
    case OV_ADDI: {                                     /* the track becomes that kind: a step of undo, as its type changed is */
        const int e = C.fx_kind[C.ov_sel % 48], ty = e == ADDI_KIT ? TY_KIT : e == ADDI_SMP ? TY_SAMPLER : e == ADDI_AUDIO ? TY_AUDIO : TY_SYNTH;
        char nm[16];
        snprintf(nm, sizeof nm, "%s", addi_name(e));
        C.ov = OV_NONE;
        if (cmd(FC_TRACK_TYPE, C.trk, -1, ty, ty == TY_SYNTH ? e + 1 : 0, 0, 0)) {
            C.indev[C.trk] = 0, C.nlast[C.trk] = 0;
            memset(C.page[C.trk], 0, sizeof C.page[C.trk]);
            msg(nm, "ADDED");
        }
        return;
    }
    case OV_ENGINE: {
        const int e = C.fx_kind[C.ov_sel % 48];
        C.ov = OV_NONE;
        if (e == t->engine) {
            say_view();
            return;
        }
        if (cmd(FC_ENGINE, C.trk, -1, e, 0, 0, 0)) {
            memset(C.page[C.trk], 0, sizeof C.page[C.trk]);
            msg(dev_engine(e)->name, "IN ITS PLACE");
        }
        return;
    }
    case OV_PTOOLS: {                                   /* done to the chosen pad, or the sound shown; the list stays for another */
        const int what = C.ptool[C.ov_sel % 6] % PT_N, pad = t->pad_sel & (FD_NPAD - 1), place = t->type == TY_KIT ? m_cur_slot(t) : 0;
        char a[12];
        snprintf(a, sizeof a, "PAD %d", pad + 1);
        if (t->type == TY_AUDIO) {                      /* an audio track: the chosen clip's sound (docs/M0-AUDIT.md 121) */
            if (what != PT_TRIM && what != PT_NORM)
                return;
            if (cmd(FC_SAMPLE_EDIT, C.trk, c_lo_sel(C.trk), 0, what == PT_NORM, 0, 0)) {
                toast(PT_NAME[what], "DONE");
                say(what == PT_NORM ? "The clip's sound, made as loud as it can be" : "The clip's sound, trimmed to the stretch it plays");
            }
            return;
        }
        if (t->type != TY_KIT && t->type != TY_SAMPLER) {
            C.ov = OV_NONE;
            return;
        }
        if (what == PT_BAKE || what == PT_BAKENEW) {
            if (cmd(FC_PAD_BAKE, C.trk, -1, pad, 0, what == PT_BAKENEW ? 512 : 0, -1)) {
                g_baking = 1 + pad;
                toast("BAKING", a);
                say(what == PT_BAKENEW ? "Baking pad %d onto the first empty pad" : "Baking pad %d into one sound", pad + 1);
            }
        } else if (cmd(FC_SAMPLE_EDIT, C.trk, -1, place, what == PT_NORM, 0, 0)) {
            toast(PT_NAME[what], "DONE");
            say(what == PT_NORM ? "%s, made as loud as it can be" : "%s, trimmed to where it starts and ends", t->type == TY_KIT ? c_slot_name(C.trk, place) : "The sound");
        }
        return;
    }
    case OV_ROUTE:                                      /* a place: on, or off */
        rt_set(C.ov_sel, !rt_on(C.ov_sel));
        return;
    case OV_RECM:                                       /* a choice: the next, and round, as the settings' (docs/BETA19-SPEC.md 6) */
        recm_put(C.ov_sel, (recm_get(C.ov_sel) + 1) % recm_n(C.ov_sel));
        return;
    case OV_SETUP:                                      /* a choice: the next, and round */
        if (C.ov_sel == ST_PAGE) {                      /* where the page is: shown whole, and said */
            char a[20] = "NO PAGE", b[20] = "HERE";
            const char *colon = strchr(C.page_addr, ':');
            if (colon)
                snprintf(a, sizeof a, "%.*s", (int)(colon - C.page_addr > 19 ? 19 : colon - C.page_addr), C.page_addr), snprintf(b, sizeof b, "PORT %.10s", colon + 1);
            toast(a, b);
            setup_say(ST_PAGE);
        } else if (C.ov_sel == ST_REPORT) {             /* written by app.c, outside the lock; said when it is there (c_report_done) */
            if (!C.rep_ask) {
                C.rep_ask = 1;
                toast("SAVE REPORT", "SAVING");
                say("Saving the report");
            }
        } else if (C.ov_sel == ST_ABOUT) {              /* the version and the commit, shown whole, and said */
            char b[20];
            snprintf(b, sizeof b, "%.19s", fd_commit());
            for (int i = 0; b[i]; i++)
                b[i] = (char)toupper((unsigned char)b[i]);
            toast(fd_version(), b);
            setup_say(ST_ABOUT);
        } else if (C.ov_sel == ST_BETA || C.ov_sel == ST_BATTERY)
            setup_say(C.ov_sel);
        else if (C.ov_sel == ST_SOUND)                  /* the Move's own sound back; with nothing keeping it quiet, only said */
            setup_read(ST_SOUND) ? setup_say(ST_SOUND) : setup_put(ST_SOUND, 0);
        else if (C.ov_sel != ST_EXIT)
            setup_put(C.ov_sel, (setup_get(C.ov_sel) + 1) % setup_n(C.ov_sel));
        else
            C.leave = 1;
        return;
    case OV_TRACK: {
        const int what = C.trow[C.ov_sel % 12], tk = C.trk, step = C.ov_step;
        if (C.trow_sx) {                                /* a return's or the master's (281): its effects racks */
            const int st = FD_NT + (C.trow_sx - 1) % 3;
            C.ov = OV_NONE;
            if (what == TR_LOADR) lib_open_fx(st);
            else if (what == TR_SAVER) lib_save_fx(st);
            return;
        }
        char a[12];
        snprintf(a, sizeof a, "TRACK %d", tk + 1);
        if (what == TR_COLOUR) {                        /* the next, and round; the list stays (549) */
            trow_colour_turn(1, 1);
            return;
        }
        if (what == TR_NAME) {
            ov_open(OV_NAME);
            snprintf(C.nm, sizeof C.nm, "%.10s", t->name), C.nm_ch = 0, C.nm_for = NM_TRACK;
            C.nm_pos = (uint8_t)strlen(C.nm), C.nm_edit = C.nm_ok = C.nm_hn = C.nm_hi = C.nm_strip = 0;
            say("Name of track %d: %s. The wheel moves along it, a press opens a letter for the wheel, and knob 1 changes the letter. The pads type, Delete takes a letter away, knob 8 makes a name up. Capture keeps the name, Back leaves", tk + 1, C.nm);
        } else if (what == TR_COPY) C.trkto_for = 0, ov_open(OV_TRKTO);
        else if (what == TR_ADD) ov_open(OV_ADDI);
        else if (what == TR_PRESETS) ov_open(OV_SHEET);
        else if (what == TR_LOADR && (T()->type == TY_SAMPLER || T()->type == TY_AUDIO)) lib_open_fx(tk);     /* (no rack of another kind goes there: effects racks alone, 281) */
        else if (what == TR_LOADR) lib_open(2, -1);
        else if (what == TR_SAVER) lib_save(2, -1);
        else if (what == TR_SAVEFX) lib_save_fx(tk);
        else if (what == TR_WIPE) {
            C.ov = OV_NONE;
            if (cmd(FC_TRACK_CLEAR, tk, -1, 1, 0, 0, 0)) {
                C.spage[tk] = 0;
                toast(a, "CLEARED");
                say("Every clip of track %d is empty. Undo brings them back", tk + 1);
            }
        } else {
            C.ov = OV_NONE;
            if (cmd(FC_TRACK_CLEAR, tk, -1, 0, 0, 0, 0)) {
                C.indev[tk] = 0, C.nlast[tk] = 0, C.spage[tk] = 0, C.dev[tk] = DV_SOUND, C.tset = 0;
                memset(C.page[tk], 0, sizeof C.page[tk]);
                toast(a, "REMOVED");
                say("Track %d is empty: no instrument, no effects, no clips. Undo brings it back", tk + 1);
            }
        }
        if (C.ov)
            C.ov_step = step;
        return;
    }
    case OV_MACRO:
        if (C.ov_sel == 0) {                            /* the name of the macro turned last */
            const int m = C.map_src[ML_MAC] % FD_NMAC;
            char mb[13];
            const char *was = m_mac_name(T(), m, mb);   /* (its own, or MACRO n written into mb) */
            ov_open(OV_NAME);
            snprintf(C.nm, sizeof C.nm, "%.12s", was), C.nm_ch = 0, C.nm_for = NM_MACRO;
            C.nm_pos = (uint8_t)strlen(C.nm), C.nm_edit = C.nm_ok = C.nm_hn = C.nm_hi = C.nm_strip = 0;
            say("Name of macro %d: %s. The wheel moves along it, knob 1 changes the letter, the pads type. Capture keeps the name, Back leaves", m + 1, C.nm);
        } else
            mac_count(T()->nmac < FD_NMAC ? T()->nmac + 2 : T()->nmac);
        return;
    case OV_TRKTO: {
        const int to = trkto_at(C.ov_sel), from = C.trk;
        char a[12];
        C.ov = OV_NONE;
        if (C.trkto_for) {                              /* the list was asked for by SLICE TO KIT */
            const int n = C.trkto_for;
            C.trkto_for = 0;
            slice_to_kit(n, to);
            return;
        }
        snprintf(a, sizeof a, "TRACK %d", to + 1);
        if (cmd(FC_TRACK_COPY, to, -1, from, 0, 0, 0)) {
            C.indev[to] = 0, C.nlast[to] = 0, C.spage[to] = 0, C.dev[to] = DV_SOUND;
            memset(C.page[to], 0, sizeof C.page[to]);
            toast("COPIED TO", a);
            say("Track %d copied to track %d. Undo brings back what track %d held", from + 1, to + 1, to + 1);
        }
        return;
    }
    case OV_TYPE:
        if (C.ov_sel != t->type && cmd(FC_TRACK_TYPE, C.trk, -1, C.ov_sel, 0, 0, 0)) {
            C.indev[C.trk] = 0, C.nlast[C.trk] = 0;
            memset(C.page[C.trk], 0, sizeof C.page[C.trk]);
        }
        C.ov = OV_NONE;
        {
            char a[12];
            snprintf(a, sizeof a, "TRACK %d", C.trk + 1);
            msg(a, FD_TYPE_NAME[t->type]);
        }
        return;
    case OV_BROWSE: {                                   /* Back, a folder, or a sound: kept on the pad, which names it; the host reads it */
        char path[1300], b[20];
        if (C.br.kind[C.ov_sel] == BR_BACK) { br_up(); return; }
        if (C.br.kind[C.ov_sel] == BR_DIR) { br_enter(C.ov_sel); return; }
        if (!br_path(C.ov_sel, path, (int)sizeof path) || strlen(path) >= sizeof t->slot[0].path) {
            toast("NOT DONE", "");
            say("That sound's file could not be named: its path is too long, or it is gone");
            return;
        }
        if (t->type == TY_AUDIO) {                      /* into a place of the track's sixteen that no clip plays, as a recording
                                                           goes; then the chosen clip plays it. Undo gives the clip back what it played */
            int used = 0, place = -1, i;
            c_ov_item(C.ov_sel, b, sizeof b);
            for (i = 0; i < FD_NCA; i++)                /* (the timeline's own clips play them too: 588) */
                if (t->clip[i].au)
                    used |= 1 << (t->clip[i].au - 1);
            for (i = 0; i < 16 && place < 0; i++)
                if (!(used >> i & 1))
                    place = i;
            C.ov = OV_NONE;
            if (place < 0) {
                toast("NOT DONE", "");
                say("Every sound of that track is played by a clip: empty one first");
                return;
            }
            if (!cmdq(FC_PAD_FILE, C.trk, -1, -1, place, 0, 0, 0, path, (int)strlen(path))) {
                refused();
                return;
            }
            c_snd_lay(C.trk, c_lo_sel(C.trk), place, b);
            return;
        }
        if (C.br.zones && !strncmp(path, "builtin:", 8)) {     /* (a starter sound is in the program, not a file a zone can read) */
            toast("NOT DONE", "");
            say("ZONES plays sound files: choose one from your own samples or the Move's library");
            return;
        }
        if (C.br.zones) {                               /* ZONES: the sound as a new zone, on the key its name ends in, else past the others */
            int key = zone_key_of_name(path), z, hi = -1;
            for (z = 0; z < t->nzone; z++)
                hi = (int)t->zone[z][ZF_HI] > hi ? (int)t->zone[z][ZF_HI] : hi;
            if (key < 0)
                key = hi < 0 ? 60 : hi < 127 ? hi + 1 : 127;
            c_ov_item(C.ov_sel, b, sizeof b);
            keep("ZONE");
            if (!cmdq(FC_ZONE, C.trk, -1, -1, 1, key, key, 0, path, (int)strlen(path))) {
                g_keep = 0;
                refused();
                return;
            }
            g_keep = 0;
            C.ov = OV_NONE;
            toast("ADDED", b);
            say("%s added as zone %d, on %s. Zones: %d", b, (int)R.result + 1, zone_note(key), t->nzone);
            return;
        }
        if (C.br.multi) {                               /* an instrument: asked for now, and said again when it has been read (multi_tick) */
            if (br_load(C.ov_sel)) {
                c_ov_item(C.ov_sel, b, sizeof b);
                toast("LOADING", b);
                say("Loading %s", b);
                C.ov = OV_NONE;
            }
            return;
        }
        if (C.br.loaded == C.ov_sel || br_load(C.ov_sel)) {     /* (it is there already, unless the press came before the wheel had rested) */
            c_ov_item(C.ov_sel, b, sizeof b);
            C.br.strike = 0;
            msg("LOADED", b);
        }
        C.ov = OV_NONE;
        return;
    }
    case OV_FX: {
        const int kind = C.fx_kind[C.ov_sel % 48], at = C.fx_at;
        const char *name = dev_insert(kind)->name;
        C.ov = OV_NONE;
        if (at <= -2) {                                 /* on a strip, at the end of its chain: the wheel stands on it (227) */
            const int s = -2 - at;
            if (!sx_fx(s, 0, kind, 0))
                return;
            C.sxsel[s] = m_sx_n(&P, s), C.sxpg[s][m_sx_n(&P, s) - 1] = 0;
            msg(name, "ADDED");
            return;
        }
        if (at >= 0 && C.fx_sx) {                       /* replacing a strip's effect, from its options list (264): in its place, as a track's */
            const int s = C.fx_sx - 1;
            if (kind != m_sx_kind(&P, s, at) && sx_fx(s, 5, at, (float)kind)) {
                C.sxpg[s][at & (FD_NINS - 1)] = 0;
                msg(name, "IN ITS PLACE");
            }
            return;
        }
        if (at < 0) {                                   /* a new one, after the others: the wheel stands on it */
            if (!cmd(FC_INSERT_ADD, C.trk, -1, -1, kind, 0, 0))
                return;
            if (R.result < 0) {
                msg("NO ROOM", "FOR EFFECTS");
                return;
            }
            C.dev[C.trk] = DV_OF_SLOT(R.result), C.page[C.trk][C.dev[C.trk]] = 0;
            msg(name, "ADDED");
        } else if (kind != t->ins[at] && cmd(FC_INSERT_SET, C.trk, -1, at, kind, 0, 0)) {
            C.page[C.trk][DV_OF_SLOT(at)] = 0;
            msg(name, "IN ITS PLACE");
        }
        return;
    }
    case OV_MFX: {
        const int kind = C.fx_kind[C.ov_sel % 48], at = C.fx_at;
        const char *name = dev_mfx(kind)->name;
        C.ov = OV_NONE;
        if (at < 0) {                                   /* a new one, after the others: the wheel stands on it */
            if (!cmd(FC_MIDI_FX, C.trk, -1, 1, -1, kind, 0))
                return;
            C.dev[C.trk] = DV_MFX1 + R.result, C.page[C.trk][C.dev[C.trk]] = 0;
            msg(name, "ADDED");
        } else if (kind != t->mfx[at & (FD_NMFX - 1)] && cmd(FC_MIDI_FX, C.trk, -1, 0, at, kind, 0)) {
            C.page[C.trk][DV_MFX1 + at] = 0;
            msg(name, "IN ITS PLACE");
        }
        return;
    }
    case OV_MOD: {
        const int kind = C.fx_kind[C.ov_sel % 48], at = C.fx_at;
        char b[16];
        C.ov = OV_NONE;
        if (C.mod_sx) {                                 /* a strip's (248): a new one after its others, the chain on it */
            const int s = C.mod_sx - 1;
            C.mod_sx = 0;
            if (!cmd(FC_MOD, FD_NT + s, -1, 1, -1, kind, 0))
                return;
            C.sxin[s] = 1, C.sxsel[s] = (uint8_t)(SXB_MOD0 + R.result), C.sxmpg[s][R.result & (FD_NMOD - 1)] = 0;
            snprintf(b, sizeof b, "%s %d", FD_MOD_NAME[kind], R.result + 1);
            toast(b, "ADDED");
            say("%s added to %s. Shift and a press of the wheel: MAP, to have it move a value", b, sx_name(s));
            return;
        }
        if (at < 0) {                                   /* a new one, after the others: the wheel stands on it */
            if (!cmd(FC_MOD, C.trk, -1, 1, -1, kind, 0))
                return;
            C.dev[C.trk] = DV_MOD1 + R.result, C.page[C.trk][C.dev[C.trk]] = 0;
            snprintf(b, sizeof b, "%s %d", FD_MOD_NAME[kind], R.result + 1);
            toast(b, "ADDED");
            say("%s added. Shift and a press of the wheel: MAP, to have it move a value", b);
        } else if (kind != t->mod[at & (FD_NMOD - 1)] && cmd(FC_MOD, C.trk, -1, 0, at, kind, 0)) {
            C.page[C.trk][DV_MOD1 + at] = 0;
            snprintf(b, sizeof b, "%s %d", FD_MOD_NAME[kind], at + 1);
            toast(b, "IN ITS PLACE");
            say("%s in its place. What followed the one before let go", b);
        }
        return;
    }
    case OV_MODOPT: {
        const int at = C.fx_at & (FD_NMOD - 1), sel = C.ov_sel;
        C.ov = OV_NONE;
        if (sel == MD_MAP) { C.map_src[ML_MOD] = at; map_enter(ML_MOD); }
        else if (sel == MD_MAPS) ov_open(OV_MODMAP);
        else if (sel == MD_REPLACE) C.mod_sx = 0, ov_open(OV_MOD);
        else if (sel == MD_POWER) device_power(DV_MOD1 + at);
        else if (sel == MD_REMOVE) mod_remove(at);
        else if (sel == MD_COPY) dev_copy(FD_PLACE_MOD + at);
        else dev_paste(FD_PLACE_MOD + at);
        return;
    }
    case OV_WTAB: {                                     /* a table: the oscillator takes it, and the list stays to try the next */
        const int id = WV_TAB + 12 * (C.fx_at & 1);
        char b[48];
        if (param(C.trk, DV_SOUND, id, (float)C.ov_sel, -1)) {
            c_ov_item(C.ov_sel, b, sizeof b);
            toast(C.fx_at ? "TABLE B" : "TABLE A", b);
            say("Table %c, %s", C.fx_at ? 'B' : 'A', b);
        }
        return;
    }
    case OV_PATCH: {                                    /* a cable: its FROM, then its TO; with Delete, pulled out */
        const int k = C.ov_edit ? C.fx_at & (QT_NCABLE - 1) : C.ov_sel & (QT_NCABLE - 1);
        if (C.ov_edit == 0 && C.del.down) {
            C.del.used = 1;
            if (!pt_plugged(k)) { say("Cable %d is not plugged in", k + 1); return; }
            param(C.trk, DV_SOUND, QT_C0 + 3 * k, 0, -1), param(C.trk, DV_SOUND, QT_C0 + 3 * k + 1, 0, -1);
            toast("CABLE", "PULLED OUT");
            say("Cable %d pulled out", k + 1);
            return;
        }
        if (C.ov_edit == 0) {
            C.fx_at = k;
            pt_stage(1, pt_get(QT_C0 + 3 * k));
            say("Cable %d, from. %s", k + 1, C.ov_sel ? QT_OUT_SAY[C.ov_sel % QO_N] : "Pull the cable out");
            return;
        }
        if (C.ov_edit == 1 && C.ov_sel == 0) {          /* PULL OUT */
            param(C.trk, DV_SOUND, QT_C0 + 3 * k, 0, -1), param(C.trk, DV_SOUND, QT_C0 + 3 * k + 1, 0, -1);
            pt_stage(0, k);
            toast("CABLE", "PULLED OUT");
            say("Cable %d pulled out", k + 1);
            return;
        }
        if (C.ov_edit == 1) {
            C.pt_src = C.ov_sel;
            pt_stage(2, pt_get(QT_C0 + 3 * k + 1) - 1);
            say("To. %s", QT_IN_SAY[(C.ov_sel + 1) % QI_N]);
            return;
        }
        {
            const int dst = C.ov_sel + 1, fresh = !pt_plugged(k);
            param(C.trk, DV_SOUND, QT_C0 + 3 * k, (float)C.pt_src, -1), param(C.trk, DV_SOUND, QT_C0 + 3 * k + 1, (float)dst, -1);
            if (fresh)                                  /* a new cable is full strength, as a real one is */
                param(C.trk, DV_SOUND, QT_C0 + 3 * k + 2, 1, -1);
            pt_stage(0, k);
            toast(QT_OUT_NAME[C.pt_src % QO_N], QT_IN_NAME[dst % QI_N]);
            say("Cable %d, %s to %s, %d percent", k + 1, QT_OUT_SAY[C.pt_src % QO_N], QT_IN_SAY[dst % QI_N], fresh ? 100 : pt_depth(k));
        }
        return;
    }
    case OV_MODMAP: {                                   /* a press: switched off or on; with Delete, taken away */
        const fd_map *m = mm_at(C.ov_sel);
        const int src = C.fx_at & (FD_NMOD - 1), off = m && (m->flags & MF_OFF) != 0, del = C.del.down != 0, keep = C.ov_sel;
        char w[24], sp[64];
        if (!m) {                                       /* (gone meanwhile) */
            C.ov = OV_NONE;
            say("%s moves nothing now", mod_name(src));
            return;
        }
        map_where(C.trk, m, w, sizeof w, sp, sizeof sp);
        if (del) C.del.used = 1;
        if (!cmd(FC_MAP, C.trk, -1, m->param, ML_MOD + 16 * src + 1024 * (del ? 4 : 3), (int)m->inst, del ? 0 : (float)off))
            return;
        if (del) {
            int i, n = 0;
            for (i = 0; i < t->nmap; i++)
                n += t->map[i].layer == ML_MOD && t->map[i].src == src;
            toast(w, "LET GO");
            if (!n) {                                   /* the last: the list has nothing more to show */
                C.ov = OV_NONE;
                say("%s no longer follows %s, which moves nothing now", sp, mod_name(src));
                return;
            }
            ov_open(OV_MODMAP);
            C.ov_sel = clampi(keep, 0, C.ov_n - 1);
            say("%s no longer follows %s. %d left", sp, mod_name(src), n);
        } else {
            toast(w, off ? "ON" : "OFF");
            say("%s %s", sp, off ? "follows it again" : "switched off");
        }
        return;
    }
    case OV_MFXOPT: {
        const int at = C.fx_at, sel = C.ov_sel;
        C.ov = OV_NONE;
        if (sel == MO_REPLACE) ov_open(OV_MFX);
        else if (sel == MO_POWER) device_power(DV_MFX1 + at);
        else if (sel == MO_REMOVE) mfx_remove(at);
        else if (sel == MO_LOADP) lib_open(0, FD_PLACE_MFX + at);
        else if (sel == MO_SAVEP) lib_save(0, FD_PLACE_MFX + at);
        else if (sel == MO_COPY) dev_copy(FD_PLACE_MFX + at);
        else if (sel == MO_PASTE) dev_paste(FD_PLACE_MFX + at);
        else if (sel == MO_MACMAP) map_enter(ML_MAC);
        else if (sel == MO_RND || sel == MO_EXP) map_enter(sel == MO_RND ? ML_RND : ML_EXP);
        else if (sel == MO_MACROS) mac_enter();
        else if (cmd(FC_MIDI_FX, C.trk, -1, 4, at, 0, 0))
            msg("MONITOR", "CLEARED");
        return;
    }
    case OV_SRC: {                                      /* a sample where a sample is: left as it is, its sound kept */
        const int pad = m_cur_slot(t), sel = C.ov_sel, was = t->slot[pad].src == SRC_DRUM;       /* (the chosen pad's chosen layer: its place) */
        char b[12];
        C.ov = OV_NONE;
        if (pad < FD_NPAD) snprintf(b, sizeof b, "PAD %d", pad + 1);
        else snprintf(b, sizeof b, "LAYER %d", t->lay_sel + 1);
        if (!sel && !was) {
            say_view();
            return;
        }
        if (cmd(FC_PAD_SOURCE, C.trk, -1, pad, sel ? SRC_DRUM : SRC_SAMPLE, sel ? sel - 1 : 0, 0))
            msg(b, sel ? m_drum_preset_name(sel - 1) : "SAMPLE");
        return;
    }
    case OV_SEQ: {
        const int seq = seq_at(C.ov_sel);
        C.ov = OV_NONE;
        const int was = t->seq;
        if (seq != t->seq && cmd(FC_SEQ_TYPE, C.trk, -1, seq, 0, 0, 0)) {
            memset(C.page[C.trk], 0, sizeof C.page[C.trk]);
            C.trig_view = 0;
            if (t->type == TY_KIT && (seq == SQ_LANES || seq == SQ_STEP) && (was == SQ_LANES || was == SQ_STEP)) {    /* a kit between STEP and LANES: what that does to its steps, as the page says it (docs/mockups/lanes-move 5) */
                toast(SEQ_NAME[seq], "SEQUENCER");
                say(seq == SQ_LANES ? "LANES. EVERY PAD ON A STEP TAKES THE STEP'S RATCHET, CHANCE AND CONDITION." : "STEP. EACH STEP KEEPS THE VALUES OF ITS LOWEST PAD.");
            } else
                msg(SEQ_NAME[seq], "SEQUENCER");
        }
        return;
    }
    case OV_TOOLS:                                      /* a press does it, and the belt stays for another */
        tool_apply(c_tool_at(C.ov_sel));
        return;
    case OV_RET: {                                      /* the other return may hold it already: said, and nothing changes */
        const int bus = C.fx_at & 1, sel = C.ov_sel, kind = sel < 3 ? sel : FD_RET_INS + C.fx_kind[(sel - 3) % 48];
        C.ov = OV_NONE;
        if (cmd(FC_RETURN_SET, -1, -1, bus, kind, 0, 0))
            msg(SP_NAME[SP_RA + bus], m_return_dev(&P, bus)->name);
        return;
    }
    case OV_FXOPT: {
        const int at = C.fx_at, sel = C.ov_sel;
        if (sel >= 9 && sel < fxopt_n()) {              /* EQ 8's switch: stepped on, the list stays */
            e8sw_step(sel, 1);
            return;
        }
        C.ov = OV_NONE;
        if (C.fx_sx && sel != 0 && sel != 3 && sel != 4) {      /* on a strip's effect: the same rows, each done to the strip (264) */
            const int s = C.fx_sx - 1;
            if (sel == 1) {
                if (sx_fx(s, 3, at, m_sx_off(&P, s, at) ? 1.0f : 0.0f))
                    msg(m_sx_dev(&P, s, at)->name, m_sx_off(&P, s, at) ? "OFF" : "ON");
            } else if (sel == 2) {
                char nm[20];
                snprintf(nm, sizeof nm, "%.19s", m_sx_dev(&P, s, at)->name);
                if (sx_fx(s, 1, at, 0)) {
                    memmove(&C.sxpg[s][at], &C.sxpg[s][at + 1], (size_t)(FD_NINS - 1 - at)), C.sxpg[s][FD_NINS - 1] = 0;
                    C.sxsel[s] = (uint8_t)clampi(at + 1, 0, c_sx_boxes(s) - 1);
                    msg(nm, "REMOVED");
                }
            } else if (sel == fxopt_n()) sx_dev_copy(s, at);
            else if (sel == fxopt_n() + 1) sx_dev_paste(s, at);
            else if (sel == 8) {                        /* its MACROS: the strip's own page of them (248) */
                C.sxsel[s] = SXB_MACS, C.sxin[s] = 2;
                say_view();
            } else {                                    /* RANDOM, HAND MAP, MACRO MAP: into the effect, mapping (HAND MAP says why a strip has none) */
                C.sxin[s] = 2, C.sxsel[s] = (uint8_t)(at + 1);
                map_enter(sel == 5 ? ML_RND : sel == 6 ? ML_EXP : ML_MAC);
            }
            return;
        }
        if (sel == 0) ov_open(OV_FX);
        else if (sel == 1) device_power(DV_OF_SLOT(at));
        else if (sel == 2) fx_remove(at);
        else if (sel == 3) lib_open(0, at);
        else if (sel == 4) lib_save(0, at);
        else if (sel == fxopt_n()) dev_copy(at);
        else if (sel == fxopt_n() + 1) dev_paste(at);
        else if (sel == 8) mac_enter();
        else map_enter(sel == 5 ? ML_RND : sel == 6 ? ML_EXP : ML_MAC);
        return;
    }
    case OV_SHEET: {
        const int what = C.sheet[C.ov_sel % 16];
        C.ov = OV_NONE;
        if (what == SH_SRC) ov_open(OV_SRC);
        else if (what == SH_ZADD) ov_open(OV_BROWSE);
        else if (what == SH_ZDEL) zone_remove();
        else if (what == SH_KEEP) bk_do(BKA_KEEP);
        else if (what == SH_STN) ov_open(OV_STN);
        else if (what == SH_LOADP) lib_open(0, -1);
        else if (what == SH_SAVEP) lib_save(0, -1);
        else if (what == SH_LOADK) lib_open(1, -1);
        else if (what == SH_SAVEK) lib_save(1, -1);
        else if (what == SH_LOADC) lib_open(2, -1);
        else if (what == SH_SAVEC) lib_save(2, -1);
        else if (what == SH_SAVEF) lib_save_fx(C.trk);
        else if (what == SH_MACROS) mac_enter();
        else if (what == SH_COPY) dev_copy(-1);
        else if (what == SH_PASTE) dev_paste(-1);
        else {
            C.dev[C.trk] = DV_SOUND;
            map_enter(what == SH_RND ? ML_RND : what == SH_EXP ? ML_EXP : ML_MAC);
        }
        return;
    }
    case OV_STN: rx_list_do(C.ov_sel); return;          /* what a station of BAD RECEPTION plays (808) */
    case OV_LIB: {
        /* A press loads. A preset's loading is a step of undo. A kit's is not, so the first press on a kit only says
         * so and a second within four seconds does it. Delete + a press forgets the one under the wheel, asked twice
         * the same way: its file is gone for good */
        const int forget = C.del.down != 0, code = 1 + C.ov_sel + (forget ? 1000 : 0), moves = C.lib_kit == 1 && C.ov_sel >= C.lib_mine;
        const int fxr = C.lib_kit == 2 && C.lib_fxat >= 0 && C.ov_sel >= C.lib_fxat;      /* an effects rack (281): onto the effects, never a kind of track */
        const int other = C.lib_kit == 2 && C.ov_sel >= C.lib_mine && !fxr;
        char shown[48];
        c_ov_item(C.ov_sel, shown, sizeof shown);
        if (!C.lib_kit && C.lib_tone && C.ov_sel >= C.lib_mine) {      /* one of FIZZ's factory sounds (or JUNE's ..): it is in the engine, not in a file */
            if (forget) {
                toast("FACTORY", "IT STAYS");
                say("%s is a factory sound. It cannot be forgotten", shown);
                return;
            }
            C.ov = OV_NONE;
            if (cmd(FC_ENGINE, C.trk, -1, T()->engine, C.ov_sel - C.lib_mine, 0, 0)) {
                msg("LOADED", shown);
                say("Loaded %s on track %d", shown, C.trk + 1);
            }
            return;
        }
        if (!C.lib_kit && C.lib_fxk && C.ov_sel >= C.lib_mine) {      /* an effect's factory preset: in the engine, not in a file; loaded as a file's is */
            size_t n = 0;
            char *text;
            if (forget) {
                toast("FACTORY", "IT STAYS");
                say("%s is a factory preset. It cannot be forgotten", shown);
                return;
            }
            C.ov = OV_NONE;
            text = st_fx_preset_text(C.lib_fxk, C.ov_sel - C.lib_mine, &n);
            if (text && cmdq(FC_PRESET_LOAD, C.fx_sx && C.lib_place >= 0 && C.lib_place < FD_PLACE_MFX ? FD_NT + C.fx_sx - 1 : C.trk, -1, -1, C.lib_place, 0, 0, 0, text, (int)n)) {
                msg("LOADED", shown);
                if (C.fx_sx && C.lib_place >= 0 && C.lib_place < FD_PLACE_MFX) say("Loaded %s on %s", shown, sx_name(C.fx_sx - 1));
                else say("Loaded %s on track %d", shown, C.trk + 1);
            } else
                refused();
            free(text);
            return;
        }
        if (forget && moves) {                          /* one of the Move's own: nothing of the Move's is taken away */
            toast("THE MOVE'S", "IT STAYS");
            say("%s is one of the Move's own kits. It cannot be forgotten", shown);
            return;
        }
        if (forget && !(C.sure == code && C.now < C.sure_until)) {
            C.sure = code, C.sure_until = C.now + 4000u;
            toast("FORGET IT?", "PRESS: YES");
            say("Forget %s for good? Press again", C.browse[C.ov_sel % NBROWSE]);
            return;
        }
        C.sure = 0;
        if (other && !forget && C.lib_conv != 1 + C.ov_sel) {     /* another kind's rack: the track becomes that kind, asked first (docs/DEVICES-PLAN.md 7.4) */
            const int syn = T()->type == TY_SYNTH;
            C.lib_conv = 1 + C.ov_sel;
            toast("CONVERT TRACK?", "PRESS: CONVERT");
            say("Track %d is %s. Your rack %s is %s. Convert the track? Its clips stay; %s Undo brings it all back. Press to convert, Back for no",
                C.trk + 1, syn ? "a synth" : "a kit", C.browse[C.ov_sel % NBROWSE], syn ? "a kit" : "a synth",
                syn ? "its notes play the pads they fall on." : "a kit's notes play the synth's keys.");
            return;
        }
        if (other)                                      /* (its file, and its sounds, are in the other kind's folder) */
            snprintf(C.lib_sub, sizeof C.lib_sub, "%s", C.lib_osub);
        if (fxr)
            snprintf(C.lib_sub, sizeof C.lib_sub, "fx-chains");
        if (!other)
            C.lib_conv = 0;
        if (C.lib_kit && !forget && C.kit_prev && C.kit_row == C.ov_sel && !C.lib_ask) {      /* the kit on the pads already: kept. Undo brings the old one back */
            C.kit_prev = 0, C.lib_land = 0, C.ov = OV_NONE;
            msg(C.lib_kit == 2 ? "RACK LOADED" : "KIT LOADED", shown);
            return;
        }
        if (C.lib_kit && C.kit_prev) {                  /* another was on the pads: the track as it was first, so that undo goes back to that */
            cmdq(FC_UNDO, -1, -1, -1, 0, 0, 0, 0, 0, 0);
            C.kit_prev = 0;
        }
        C.lib_land = 0, C.lib_prev = 0;
        snprintf(C.lib_name, sizeof C.lib_name, "%.23s", moves ? shown : C.browse[C.ov_sel % NBROWSE]);
        snprintf(C.lib_rel, sizeof C.lib_rel, "%s", moves ? C.browse[C.ov_sel % NBROWSE] : "");
        C.lib_ask = forget ? (C.lib_kit ? LIB_FORGET_KIT : LIB_FORGET_PRESET) : C.lib_kit ? LIB_LOAD_KIT : LIB_LOAD_PRESET;
        C.lib_t = !C.lib_kit && C.fx_sx && C.lib_place >= 0 && C.lib_place < FD_PLACE_MFX ? FD_NT + C.fx_sx - 1 : fxr ? C.lib_fxt : C.trk;     /* (a strip's effect: loaded into the strip's place, 264; an effects rack where its list was opened for, 281) */
        C.ov = OV_NONE;
        return;
    }
    default:
        C.ov = OV_NONE;
        say_view();
        return;
    }
}

/* ------------------------------------------------------------------ the loop and its pages (7.4) */
static void loop_text(const fd_clip *c, char *out, int cap)
{
    const int full = c->len / 16, rest = c->len % 16;
    if (!full) snprintf(out, (size_t)cap, "%d STEP%s", rest, rest > 1 ? "S" : "");
    else if (rest) snprintf(out, (size_t)cap, "%d PAGE%s + %d", full, full > 1 ? "S" : "", rest);
    else snprintf(out, (size_t)cap, "%d PAGE%s", full, full > 1 ? "S" : "");
}

void loop_show(void) { C.pop = POP_LOOP, C.pop_until = C.now + 1000u; }     /* the Loop screen, for a second after Loop is let go too; what changed is said by whoever changed it */
void loop_pop(void)
{
    char b[20];
    loop_text(c_clip(), b, sizeof b);
    C.pop = POP_LOOP, C.pop_until = C.now + 1000u;
    snprintf(C.pop_num, sizeof C.pop_num, "%s", b);
    say("Loop: %s", b);
}

void lane_put_k(int which, int v, int once);
/* Under LANES a lane with a length of its own does not hear the clip's pages. So when the pages are set in Loop Mode,
 * the lanes the pads are set to (the chosen pad's, or all) give their own length up and run the clip's again: the
 * page keys are heard, and the pads then set the steps (the owner, docs/M0-AUDIT.md 96). The same step of undo */
static void lanes_follow(void)
{
    if (laning(c_lo()))
        lane_put_k(0, 0, 2);
}
static void loop_set(int la, int np, const char *what)     /* the loop: np pages from page la, the last of them as long as the loop's last page was */
{
    const fd_clip *c = c_clip();
    const int t = c_lo(), len = (np - 1) * 16 + m_clip_tail(c);
    keep(what);
    clip(FC_CLIP_LOOP, la * 16, clampi(len, 1, (FD_NPAGE - la) * 16), -1, 0);     /* (from the page's first step: the Move's loop is in pages, 531) */
    lanes_follow();
    if (C.spage[t] < c->la || C.spage[t] > m_clip_end(c))
        C.spage[t] = c->la;
    C.ghost = 0;
    loop_pop();
}

void loop_trim(void)                             /* Back held + Loop: the pages with steps on them */
{
    const fd_clip *c = c_clip();
    int a = -1, b = -1, p;
    for (p = 0; p < FD_NPAGE; p++)
        if (m_page_has(c, p)) {
            if (a < 0)
                a = p;
            b = p;
        }
    if (a < 0) {
        msg("NO STEPS", "TO TRIM TO");
        return;
    }
    loop_set(a, b - a + 1, "TRIM LOOP");
}

void page_show(int p)
{
    const fd_clip *c = c_clip();
    C.spage[c_lo()] = clampi(p, 0, FD_NPAGE - 1);
    say(C.spage[c_lo()] >= c->pages ? "Page %d, new" : "Page %d", C.spage[c_lo()] + 1);
}

static void page_copy(int from, int to)
{
    const fd_clip *c = c_clip();
    cb_step tmp;
    int i;
    keep("COPY PAGE");
    for (i = 0; i < 16 && !g_hush; i++) {           /* (stopped at the first refusal, and nothing said of it after: 465) */
        cb_take(c, from * 16 + i, &tmp);
        cb_put(to * 16 + i, &tmp);
    }
    if (to >= c->pages && !g_hush)
        clip(FC_CLIP_SPAN, -1, -1, to + 1, 0);
    say("Page %d pasted to page %d", from + 1, to + 1);
    shown("PAGE", to + 1, "PASTED");
}

void loop_step_down(int i)
{
    const fd_clip *c = c_clip();
    btn *b = &C.step[i];
    int j, other = -1;
    C.loop.used = 1;
    for (j = 0; j < 16; j++)
        if (j != i && C.step[j].down)
            other = j;
    if (C.copy.down || C.del.down) {                    /* a clipboard of the pages' own */
        if (m_page_has(c, i)) {
            C.pcb_has = i + 1, cb_unarm();
            say("Page %d copied", i + 1);
        } else if (C.pcb_has) {
            page_copy(C.pcb_has - 1, i);
            if (C.del.down) {
                int s;
                for (s = (C.pcb_has - 1) * 16; s < C.pcb_has * 16; s++)
                    clip(FC_STEP_CLEAR, s, 0, 0, 0);
                C.pcb_has = 0;
            }
        }
        return;
    }
    if (other >= 0) {                                   /* a page held, another pressed: the loop is those and between */
        const int a = other < i ? other : i;
        C.step[other].used = C.step[other].held = 1;
        loop_set(a, (other < i ? i - other : other - i) + 1, "SET LOOP");
        b->down = 1, b->used = 1, b->held = 1, b->t = C.now;
        return;
    }
    if (dbl(&C.last_page_click, &C.t_page_click, i)) {  /* a double click: that page alone */
        loop_set(i, 1, "LOOP PAGE");
        C.spage[c_lo()] = i;
        b->down = 1, b->used = 1, b->t = C.now;
        return;
    }
    b->down = 1, b->used = 0, b->held = 0, b->t = C.now;
}

void loop_step_up(int i)
{
    const fd_clip *c = c_clip();
    btn *b = &C.step[i];
    if (b->down && !b->used && !b->held) {              /* a tap: it only shows the page */
        if (C.ghost && i == C.spage[c_lo()] && i >= c->pages) {
            keep("NEW PAGES");
            if (!clip(FC_CLIP_SPAN, -1, -1, i + 1, 0) && g_hush) {      /* (REC_BUSY: said once, the ghost page left as it was: 465, 470) */
                b->down = b->held = b->used = 0;
                return;
            }
            lanes_follow();
            C.ghost = 0;
            say("New pages: the clip reaches page %d", i + 1);
        } else {
            C.ghost = 0;
            page_show(i);
        }
    }
    b->down = b->held = b->used = 0;
}

/* Loop held on a kit under LANES (docs/M0-AUDIT.md 92): a lane has its own length, speed and direction, and the pads
 * set them, for the chosen pad's lane or for every lane (the top row's fifth and sixth pads say which) */
void lane_put_k(int which, int v, int once)
{
    const int own = T()->pad_sel & (FD_NLANE - 1);
    int l;
    if (once == 1) keep_once("LANE LENGTH");
    else if (!once) keep(which == 0 ? "LANE LENGTH" : which == 1 ? "LANE SPEED" : "LANE DIRECTION");
    for (l = 0; l < FD_NLANE && !g_hush; l++)       /* (stopped at the first refusal: 465) */
        if (C.lane_all || l == own)
            clip(FC_LANE_SET, l, which, v, 0);
}
static void lane_put(int which, int v) { lane_put_k(which, v, 0); }
void loop_pad(int pad)
{
    const fd_clip *c = c_clip();
    const int r = pad / 8, col = pad % 8;
    if (r == 3 && col < DIR_N) {                        /* the direction: the lane's, or the clip's */
        const char *who = laning(c_lo()) ? (C.lane_all ? "Every lane" : c_pad_name(C.trk, T()->pad_sel & (FD_NPAD - 1))) : "Direction";
        if (laning(c_lo())) lane_put(2, col);
        else if (!param(c_lo(), DV_SEQ, CL_DIR, (float)col, -1)) {
            refused();                                  /* (said once, and no value: 465) */
            return;
        }
        if (g_hush)
            return;
        loop_show();                                    /* the Loop screen itself shows it, with the steps and the playhead under it (docs/M0-AUDIT.md 95) */
        say("%s: %s", who, FD_DIR_NAME[col]);
        return;
    }
    if (laning(c_lo()) && r == 3 && (col == 4 || col == 5)) {      /* whom the pads set: the chosen pad's lane, or every lane */
        C.lane_all = col == 5;
        pop_text("TARGET", C.lane_all ? "ALL LANES" : "SINGLE", "", (float)C.lane_all);
        say(C.lane_all ? "Target: all lanes" : "Target: single lane, %s", c_pad_name(C.trk, T()->pad_sel & (FD_NPAD - 1)));
        return;
    }
    if (laning(c_lo()) && r <= 1) {                      /* a lane's length: on the page shown, a pad a step */
        const int len = clampi(C.spage[c_lo()] * 16 + (1 - r) * 8 + col + 1, 1, FD_LANE_MAX);
        char b[8];
        lane_put(0, len);
        snprintf(b, sizeof b, "%d", len);
        loop_show();                                    /* the Loop screen itself shows it, with the steps and the playhead under it (docs/M0-AUDIT.md 95) */
        say("%s: %d steps", C.lane_all ? "Every lane" : c_pad_name(C.trk, T()->pad_sel & (FD_NPAD - 1)), len);
        return;
    }
    if (laning(c_lo()) && r == 2) {
        lane_put(1, col);
        loop_show();                                    /* the Loop screen itself shows it, with the steps and the playhead under it (docs/M0-AUDIT.md 95) */
        say("%s, speed: %s", C.lane_all ? "Every lane" : c_pad_name(C.trk, T()->pad_sel & (FD_NPAD - 1)), FD_SPEED_SAY[col]);
        return;
    }
    if (r <= 1) {                                       /* the two lower rows: the loop's last page's length */
        const int k = (1 - r) * 8 + col + 1;
        keep("LOOP LENGTH");
        clip(FC_CLIP_SPAN, -1, m_clip_end(c) * 16 + k - m_clip_start(c), -1, 0);     /* (the end alone: the loop's start kept, 531) */
        if (!g_hush)                                    /* (a REC_BUSY refusal: no pop of a length not set; 465, 470) */
            loop_pop();
    } else if (r == 2) {                                /* the speeds */
        if (!param(c_lo(), DV_SEQ, CL_SPEED, (float)col, -1)) {
            refused();                                  /* (465) */
            return;
        }
        loop_show();                                    /* the Loop screen itself shows it, with the steps and the playhead under it (docs/M0-AUDIT.md 95) */
        say("Speed: %s", FD_SPEED_SAY[col]);
    } else if (col >= 6) {                              /* the feel, under the right hand */
        if (!param(c_lo(), DV_SEQ, CL_FEEL, (float)(col - 6), -1)) {
            refused();                                  /* (465) */
            return;
        }
        loop_show();                                    /* the Loop screen itself shows it, with the steps and the playhead under it (docs/M0-AUDIT.md 95) */
        say("Feel: %s", c->feel ? "triplet" : "straight");
    }
}

/* ------------------------------------------------------------------ steps in Note Mode (7.1, 7.2) */
void note_step_down(int i)
{
    const fd_clip *c = c_clip();
    const int t = c_lo(), s = C.spage[t] * 16 + i;     /* (the lane owner's: a strip's steps are worked here too, 256) */
    btn *b = &C.step[i];
    uint8_t pp[FD_CHORD], pv[FD_CHORD];
    int j, np = 0, other = -1;
    if (LT()->type == TY_AUDIO) {                      /* an audio track's clips are sound: a step pressed there says so, and is not silent */
        msg("NO STEPS", "ON AUDIO");
        return;
    }
    if (c_step_dead(t, c, s))
        return;                                         /* a triplet page's fourth step, one past a lane's end, any under TUMBLE: dark and dead */
    if (C.copy.down) { step_copy(s); return; }
    if (C.del.down) { step_delete(s); return; }
    if (C.cb_armed) {                                   /* Copy let go after copying: pasted once, Move's way */
        cb_paste(s);
        if (!g_hush)                                    /* (a paste refused leaves Copy armed and its marks: 465) */
            marks_clear();
        return;
    }
    for (j = 0; j < 32 && np < FD_CHORD; j++)
        if (C.padpitch[j] >= 0 && C.padtrk[j] == t)
            pp[np] = (uint8_t)C.padpitch[j], pv[np] = (uint8_t)(LT()->type == TY_KIT && C.nlast[t] == 1 && C.last[t][0] == pp[np] && C.lastv[t][0] ? C.lastv[t][0] : 100), np++;
    for (j = 0; j < 16; j++)
        if (j != i && C.step[j].down)
            other = j;
    if (np && other < 0) {                              /* pads, then a step: exactly the held notes */
        keep("ENTER STEP");
        if (LT()->type != TY_KIT)
            step_unfill(s);
        ctl_step_fill(s, pp, pv, np);
        set_last(c, s);
        say("Step %d on", i + 1);
        b->down = 1, b->used = 1, b->held = 1, b->t = C.now;
        return;
    }
    if (other >= 0 && other < i) {                      /* a later step: the held one's length, by span (7.2) */
        const int h = C.spage[t] * 16 + other;
        int span = 0, k, idx[FD_CHORD], n = m_step_notes(c, h, idx);
        for (k = h; k <= s; k++)
            span += !m_dead(c, k);
        C.step[other].held = C.step[other].used = 1;
        if (n) {
            const int cur = c->n[idx[0]].len;
            const int to = cur > (span - 1) * FD_SUB && cur <= span * FD_SUB ? FD_SUB : span * FD_SUB;
            int hs[1];
            hs[0] = h;
            edit_steps(hs, 1, 1, to - cur);
        }
        return;
    }
    b->down = 1, b->used = 0, b->held = 0, b->t = C.now;
}

void note_step_up(int i)
{
    const fd_clip *c = c_clip();
    const int t = c_lo(), s = C.spage[t] * 16 + i;     /* (the lane owner's, 256) */
    btn *b = &C.step[i];
    if (b->down && !b->used && !b->held) {              /* a quick click, at its release */
        if (c_step_on(t, c, s) && C.now - b->t >= FD_CLEAR_MS) {    /* a press on its way to being a hold never clears a step: let go late, it is left as it is */
            b->down = b->held = b->used = 0;
            return;
        }
        keep(c_step_on(t, c, s) ? "CLEAR STEP" : "ADD STEP");
        if (c_step_on(t, c, s)) {
            step_unfill(s);
            say("Step %d off", i + 1);
        } else if (t >= FD_NT) {                        /* a strip's step: on, at the one pitch its clip keeps (part 37; 256) */
            static const uint8_t SP[1] = { 60 }, SV[1] = { 100 };
            ctl_step_fill(s, SP, SV, 1);
            say("Step %d on", i + 1);
        } else {
            last_default();
            ctl_step_fill(s, C.last[t], C.lastv[t], C.nlast[t]);
            say("Step %d on", i + 1);
        }
    }
    if (b->down) {                                      /* BEND: its card goes with the step it was about, and the next one's notes are all chosen (809) */
        if (b->held && C.pop == POP_ENC && c_nb())
            C.pop = POP_NONE;
        nb_all();
    }
    b->down = b->held = b->used = 0;
}
