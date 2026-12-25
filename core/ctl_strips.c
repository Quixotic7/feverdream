/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* The control layer (core/ctl_core.c), its part: the strips, and the strips' clips on the Move.
 * What the parts share is in core/ctl_int.h */
#include "ctl_int.h"

static int basic_kind(int t, int *slot);
static void spm_say(int t, int slot);
static int basics_press(int t);
/* ------------------------------------------------------------------ the strips: the mixer's pages 6, 7 and 8 (docs/mockups/move-screen 34 B,
 * docs/M0-AUDIT.md 227). At the page the knobs are its MIX; a click goes into its chain, where the wheel walks MIX, the
 * effects and the +; a click on an effect goes into its pages, on the + opens the list of effects; Back comes out a level */
int c_sview(void) { return C.sview && C.mode == MODE_NOTE && !C.mixer && !C.sampling && !C.grab; }     /* the returns and the master, edited as a track (34 D) */
int c_map_here(void) { return C.mapv && ((C.mode == MODE_NOTE && !C.mixer) || c_sx_strip() >= 0); }     /* (a return's mixer page too, as among the returns: BETA-18-REVIEW B5, 293) */
int c_sx_strip(void) { return (C.mode == MODE_SESSION || C.mixer) && C.spg >= SP_RA && C.spg <= SP_MASTER ? C.spg - SP_RA : c_sview() ? C.strk : -1; }
/* A strip's chain as a track's belt (part 37; 243, 248): its MACROS, its SEQ, its effects, a + while a place is free, MIX,
 * its modulators, a + while a slot is free. A box keeps its number: 0 MIX, 1.. the effects, n + 1 their +, SXB_SEQ,
 * SXB_MOD0 + slot, SXB_MODADD, SXB_MACS. The page list has no +, and eight columns at most */
int sx_chain(int s, uint8_t *bx, int plist)
{
    const int n = m_sx_n(&P, s), m = mm_mod_n(&P.sxm[s % 3]);
    int k = 0, i;
    bx[k++] = SXB_MACS, bx[k++] = SXB_SEQ;
    for (i = 0; i < n; i++)
        bx[k++] = (uint8_t)(i + 1);
    if (!plist && n < FD_NINS)
        bx[k++] = (uint8_t)(n + 1);
    bx[k++] = 0;
    for (i = 0; i < m; i++)
        bx[k++] = (uint8_t)(SXB_MOD0 + i);
    if (!plist && m < FD_NMOD)
        bx[k++] = SXB_MODADD;
    return plist && k > 8 ? 8 : k;
}
int c_sx_boxes(int s) { uint8_t b[24]; return sx_chain(s, b, 0); }
/* MIX last in a strip's chain, as a track's (part 37; docs/M0-AUDIT.md 241): its effects, a + while a place is free, then MIX. A box keeps its number
 * (0 MIX, 1.. the effects, n + 1 the +); these say where it stands. In the page list, which has no +, MIX stands after the effects */
/* SEQ first, as a track's chain begins with its sequencer (part 37; 243): box SXB_SEQ */
int c_sx_box_at(int s, int p) { uint8_t b[24]; const int k = sx_chain(s, b, 0); return p >= 0 && p < k ? b[p] : 0; }
int c_sx_pos_of(int s, int box) { uint8_t b[24]; const int k = sx_chain(s, b, 0); int i = 0; while (i < k && b[i] != box) i++; return i < k ? i : 0; }
int c_sx_pl_box(int s, int col) { uint8_t b[24]; const int k = sx_chain(s, b, 1); return col >= 0 && col < k ? b[col] : -1; }
int c_sx_pl_col(int s, int box) { uint8_t b[24]; const int k = sx_chain(s, b, 1); int i = 0; while (i < k && b[i] != box) i++; return i < k ? i : 0; }
int c_sx_pl_n(int s) { uint8_t b[24]; return sx_chain(s, b, 1); }
int c_sx_first(int s) { return c_sx_pos_of(s, m_sx_n(&P, s) ? 1 : m_sx_n(&P, s) + 1); }
int c_sx_count(int s, int box, int *at)
{
    uint8_t b[24];
    const int k = sx_chain(s, b, 0), n = m_sx_n(&P, s);
    int i, c = 0;
    *at = 0;
    for (i = 0; i < k; i++)
        if (b[i] != SXB_MODADD && !(b[i] == n + 1 && b[i] >= 1 && b[i] <= FD_NINS)) {
            c++;
            if (b[i] == box)
                *at = c;
        }
    return c;
}
/* a box of a strip's chain with pages: an effect, or its SEQ (243). Its device, its page shown, whether it is one */
int sxb_mod(int s, int box) { return box >= SXB_MOD0 && box < SXB_MOD0 + FD_NMOD && box - SXB_MOD0 < mm_mod_n(&P.sxm[s % 3]) ? box - SXB_MOD0 : -1; }
int sxb_ok(int s, int box) { return box == SXB_SEQ || box == SXB_MACS || sxb_mod(s, box) >= 0 || (box >= 1 && box <= m_sx_n(&P, s)); }
const fd_dev *sx_mac_dev(int s);
const fd_dev *sxb_dev(int s, int box)
{
    return box == SXB_SEQ ? dev_of(C.trk, DV_SSEQ0 + s) : box == SXB_MACS ? sx_mac_dev(s) : sxb_mod(s, box) >= 0 ? dev_mod(P.sxm[s % 3].mod[sxb_mod(s, box)]) : m_sx_dev(&P, s, (box - 1) & 3);
}
uint8_t *sxb_pg(int s, int box) { return box == SXB_SEQ ? &C.sxqpg[s % 3] : box == SXB_MACS ? &C.sxmacpg[s % 3] : sxb_mod(s, box) >= 0 ? &C.sxmpg[s % 3][sxb_mod(s, box)] : &C.sxpg[s % 3][(box - 1) & 3]; }
int sxb_dv(int s, int box) { return box == SXB_SEQ ? DV_SSEQ0 + s : box == SXB_MACS ? DV_MACRO : sxb_mod(s, box) >= 0 ? DV_SMOD(s, sxb_mod(s, box)) : m_sx_dv(&P, s, box - 1); }
const char *sx_name(int s) { return s == 0 ? "Return A" : s == 1 ? "Return B" : "Master"; }
void sx_page_say(int s)                          /* "Return A. Delay, Equaliser, Mix" */
{
    char b[160];
    int i, n = 0;
    n += snprintf(b + n, sizeof b - (size_t)n, "%s.", sx_name(s));
    for (i = 0; i < m_sx_n(&P, s) && n < (int)sizeof b - 24; i++)       /* as the sound passes them: its effects, then MIX (241) */
        n += snprintf(b + n, sizeof b - (size_t)n, " %s%s,", m_sx_dev(&P, s, i)->say, m_sx_off(&P, s, i) ? ", off" : "");
    snprintf(b + n, sizeof b - (size_t)n, " Mix");
    say("%s", b);
}
static void sx_box_say(int s)                           /* "Delay, 2 of 3" */
{
    const int b = C.sxsel[s], n = m_sx_n(&P, s);
    int at;
    const int of = c_sx_count(s, b, &at);               /* (its place among the boxes that are devices: 241, 243, 248) */
    if (b == 0) say("Mix, %d of %d", at, of);
    else if (b == SXB_SEQ) say("Sequencer, %d of %d", at, of);
    else if (b == SXB_MACS) say("Macros, %d of %d", at, of);
    else if (sxb_mod(s, b) >= 0) say("%s %d%s, %d of %d", FD_MOD_NAME[P.sxm[s].mod[sxb_mod(s, b)] % MO_N], sxb_mod(s, b) + 1, P.sxm[s].modoff >> sxb_mod(s, b) & 1 ? ", off" : "", at, of);
    else if (b == SXB_MODADD) say("Add a modulator");
    else if (b <= n) say("%s%s, %d of %d", m_sx_dev(&P, s, b - 1)->say, m_sx_off(&P, s, b - 1) ? ", off" : "", at, of);
    else say("Add an effect");
}
static void sx_turn(int s, int d)
{
    const int n = m_sx_n(&P, s);
    if (C.sxin[s] == 2 && (C.sxsel[s] == SXB_SEQ || C.sxsel[s] == SXB_MACS || sxb_mod(s, C.sxsel[s]) >= 0)) {     /* in its SEQ's, its MACROS' or a modulator's pages, with no wrap (243, 248) */
        const fd_dev *dv = sxb_dev(s, C.sxsel[s]);
        uint8_t *pg = sxb_pg(s, C.sxsel[s]);
        const int was = *pg, to = clampi(was + d, 0, dv->npage > 0 ? dv->npage - 1 : 0);
        C.rstrip_until = C.now + 600u;
        if (to != was)
            *pg = (uint8_t)to, say_view();
        return;
    }
    if (C.sxin[s] == 2) {                               /* in an effect's pages: its pages, with no wrap */
        const int pl = C.sxsel[s] - 1;
        const fd_dev *dv = m_sx_dev(&P, s, pl);
        const int was = C.sxpg[s][pl], to = clampi(was + d, 0, dv->npage > 0 ? dv->npage - 1 : 0);
        if (C.set_wheel && (was + d > dv->npage - 1 || was + d < 0)) {      /* WHEEL, ALL DEVICES: on to the next effect's first page, or the last page of the one before, as on a track (33; 231) */
            int nx;
            for (nx = pl + (d > 0 ? 1 : -1); nx >= 0 && nx < n && m_sx_dev(&P, s, nx)->npage < 1; nx += d > 0 ? 1 : -1)
                ;
            if (nx >= 0 && nx < n) {
                const fd_dev *nd = m_sx_dev(&P, s, nx);
                C.sxsel[s] = nx + 1, C.sxpg[s][nx] = (uint8_t)(d > 0 ? 0 : nd->npage - 1), C.rstrip_until = C.now + 600u;
                say_view();
                return;
            }
        }
        C.rstrip_until = C.now + 600u;                  /* (the pages along the bottom at either end too, as on a track) */
        C.schead_until = C.now + 1500u;                 /* (inside SCOPE: its header over the picture for a moment, as on a track: 232) */
        if (to != was) {
            C.sxpg[s][pl] = (uint8_t)to, C.rstrip_until = C.now + 600u;
            say_view();                                 /* (said as a track's page: SCOPE's first by the kind it draws) */
        }
        return;
    }
    if (c_shift() && C.sxsel[s] >= 1 && C.sxsel[s] <= n) {     /* Shift: the effect moves along the chain, and the wheel with it */
        const int from = C.sxsel[s] - 1, to = clampi(from + d, 0, n - 1);
        if (to != from && sx_fx(s, 2, from, (float)to)) {
            const uint8_t pg = C.sxpg[s][from];
            C.sxpg[s][from] = C.sxpg[s][to], C.sxpg[s][to] = pg;
            C.sxsel[s] = to + 1;
            say("%s, place %d of %d", m_sx_dev(&P, s, to)->say, to + 1, n);
        }
        return;
    }
    {
        const int at = c_sx_pos_of(s, C.sxsel[s]), to = clampi(at + d, 0, c_sx_boxes(s) - 1);     /* (along the chain as it stands: MIX last, 241) */
        if (to != at) {
            C.sxsel[s] = (uint8_t)c_sx_box_at(s, to);
            sx_box_say(s);
        }
    }
}
static void sx_press(int s)
{
    const int n = m_sx_n(&P, s), b = C.sxsel[s];
    if (C.sxin[s] == 0) {                               /* into the chain, on its first box (its first effect; MIX is last since 241) */
        C.sxin[s] = 1, C.sxsel[s] = (uint8_t)c_sx_box_at(s, c_sx_first(s));     /* (on its first effect: 243, 248) */
        sx_box_say(s);
        return;
    }
    if (C.sxin[s] != 1)
        return;
    if (b == SXB_SEQ || b == SXB_MACS) {                /* into its SEQ's pages (243), its MACROS' (248) */
        C.sxin[s] = 2;
        say_view();
        return;
    }
    if (sxb_mod(s, b) >= 0) {                           /* a modulator: Delete takes it out, Mute switches it, Shift its list as a track's; else into its values (248) */
        const int ms = sxb_mod(s, b);
        if (C.del.down) {
            const int at = c_sx_pos_of(s, b);           /* (its place, before it goes: the mark stays there, on the neighbour that takes it, as a track's does: BETA-18-REVIEW C13, 303) */
            C.del.used = 1;
            if (cmd(FC_MOD, FD_NT + s, -1, 0, ms, 0, 0)) {
                memmove(&C.sxmpg[s][ms], &C.sxmpg[s][ms + 1], (size_t)(FD_NMOD - 1 - ms)), C.sxmpg[s][FD_NMOD - 1] = 0;
                C.sxsel[s] = (uint8_t)c_sx_box_at(s, clampi(at, 0, c_sx_boxes(s) - 1));
                msg("MODULATOR", "REMOVED");
            }
            return;
        }
        if (C.mute.down) {
            C.mute.used = 1;
            if (cmd(FC_MOD, FD_NT + s, -1, 3, ms, P.sxm[s].modoff >> ms & 1, 0))
                say("%s %d %s", FD_MOD_NAME[P.sxm[s].mod[ms] % MO_N], ms + 1, P.sxm[s].modoff >> ms & 1 ? "off" : "on");
            return;
        }
        if (c_shift()) {                                /* Shift and a press: MAP, the Capture list's way for this modulator */
            C.map_src[ML_MOD] = ms;
            map_enter(ML_MOD);
            return;
        }
        C.sxin[s] = 2;
        say_view();
        return;
    }
    if (b == SXB_MODADD) {                              /* the + after its modulators: the list of them, for this strip */
        C.fx_at = -1, C.mod_sx = (int8_t)(s + 1);
        ov_open(OV_MOD);
        return;
    }
    if (b >= 1 && b <= n) {
        if (C.del.down) {                               /* Delete held: taken out */
            const char *was = m_sx_dev(&P, s, b - 1)->name;
            char nm[20];
            snprintf(nm, sizeof nm, "%.19s", was);
            C.del.used = 1;
            if (sx_fx(s, 1, b - 1, 0)) {
                memmove(&C.sxpg[s][b - 1], &C.sxpg[s][b], (size_t)(FD_NINS - b)), C.sxpg[s][FD_NINS - 1] = 0;
                C.sxsel[s] = clampi(b, 0, c_sx_boxes(s) - 1);
                msg(nm, "REMOVED");
            }
            return;
        }
        if (C.mute.down) {                              /* Mute held: switched off or on, as a track's effect is */
            C.mute.used = 1;
            if (sx_fx(s, 3, b - 1, m_sx_off(&P, s, b - 1) ? 1.0f : 0.0f))
                say("%s %s", m_sx_dev(&P, s, b - 1)->say, m_sx_off(&P, s, b - 1) ? "off" : "on");
            return;
        }
        if (c_shift()) {                                /* Shift and a press: the track's own list of what can be done with an effect (264; was MAP straight away, 248) */
            C.fx_at = b - 1, C.fx_sx = (int8_t)(s + 1);
            ov_open(OV_FXOPT);
            return;
        }
        C.sxin[s] = 2;                                  /* into its pages */
        say_view();
        return;
    }
    if (b == n + 1 && b <= FD_NINS) {                   /* the +: the list of effects, for this strip */
        C.fx_at = -2 - s;
        ov_open(OV_FX);
        return;
    }
    say("Mix: the knobs are its level%s", s == 2 ? ", drive and glue" : " and pan");
}
static int sx_back(void)                                /* Back on a strip's page: out one level. 0: at the page already */
{
    const int s = c_sx_strip();
    if (s < 0 || C.ov || !C.sxin[s] || (c_sview() && C.sxin[s] <= 1))     /* (as a track: its chain is where it stands, 34 D) */
        return 0;
    C.sxin[s]--;
    if (C.sxin[s] == 1) sx_box_say(s);
    else sx_page_say(s);
    return 1;
}

/* ------------------------------------------------------------------ the strips' clips on the Move (docs/mockups/move-screen 34 E,
 * docs/M0-AUDIT.md 230): steps of locks only. A step held and a knob turned locks that value on it; Delete and a step
 * clears it; Copy and a step copies it, Copy and another pastes; Record and a knob, while its clip plays, locks the step
 * now; Loop held, the wheel its length and the pads its speed and direction; the arrows its pages. As a track's */
int c_ssview(void) { return C.sview && C.mode == MODE_SESSION && !C.mixer && C.spg == SP_CLIP; }     /* Session Mode among the returns: their clips (34 E) */

void wheel_turn(int d)
{
    const int t = C.trk;
    int hs[16], nh, ht, hp, i;
    bk_turned();
    if (C.ov == OV_PAGES) {
        pl_turn(d);
        return;
    }
    if (!c_arr()) C.toast_until = 0;                    /* what the wheel shows now is not hidden behind the last thing's message (a strip in the arranger hides nothing: 802), */
    for (i = 0; i < 9 && !C.touch[i]; i++)
        ;
    if (i == 9 && C.pop != POP_LOOP)                    /* nor behind the card of a knob the hand has left */
        C.pop = POP_NONE;
    if (C.sampling && !C.ov) {
        sampling_turn(d);
        return;
    }
    if (!C.ov && c_ev_own(t) >= 0 && c_arp_held() >= 0) {      /* EVIL GENIUS's OWN, a step held: the wheel is its value */
        ev_own_edit(0, d);
        return;
    }
    if (!C.ov && c_arp_front(t) && c_arp_held() >= 0) { /* an ARP's step held: the wheel is its kind */
        arp_edit(0, d);
        return;
    }
    if (C.grab && !C.ov) {                              /* Grab: how many bars */
        grab_turn(d);
        return;
    }
    if (C.ov == OV_TEMPO) {
        cmd(FC_TEMPO, -1, -1, 0, 0, 0, clampf(P.bpm + (float)d * (C.shift.down ? 0.1f : 1.0f), 40, 240));
        say("Tempo: %.1f", (double)P.bpm);
        return;
    }
    if (C.ov == OV_NAME) {                              /* a name being written: the wheel moves the mark along it, or changes the letter a press opened */
        if (C.nm_ok)
            return;
        if (C.nm_edit)
            name_letter(d);
        else {
            const int to = clampi(C.nm_pos + d, 0, (int)strlen(C.nm));
            if (to != C.nm_pos) {
                C.nm_pos = (uint8_t)to, C.nm_strip = 0;
                name_say();
            }
        }
        return;
    }
    if (C.ov == OV_PADFN && C.ov_edit) {                /* the fixed level's row is open: the wheel sets it */
        C.pf_level = clampi(C.pf_level + d, 1, 127);
        padfn_say(1);
        return;
    }
    if (C.ov) {
        const int was = C.ov_sel;
        C.ov_sel = clampi(C.ov_sel + d, 0, C.ov_n - 1);
        if (was != C.ov_sel) {
            C.tbelt_off = (float)(22 * (C.ov_sel - was));
            C.br.moved = C.now, C.br.dir = C.ov_sel > was ? 1 : -1;
            if (C.ov == OV_BROWSE)
                br_moved(C.ov_sel - was);
            if (C.ov == OV_LIB && C.lib_kit && !(C.lib_kit == 2 && C.ov_sel >= C.lib_mine) && !(C.lib_fxat >= 0 && C.ov_sel >= C.lib_fxat))     /* a kit: on the pads once the wheel rests on it (not another kind's rack: that is asked first; not an effects rack, 281) */
                C.lib_land = C.now + 350u;
            if (C.ov == OV_LIB)                         /* (a rack asked about and the wheel moved on: not converted) */
                C.lib_conv = 0;
            if (C.ov == OV_LAYOUT) {                    /* the pads are laid out so at once: seen and played before it is kept */
                param(C.trk, DV_PADS, PD_LAYOUT, (float)c_lay_at(C.ov_sel), -1);
                if (C.pop == POP_ENC)                   /* (and seen: a knob's card is in its way no more) */
                    C.pop = POP_NONE;
            }
            ov_say();
        }
        return;
    }
    if (c_arr() && held_track() < 0 && held_sx() < 0) {     /* the arranger: along the song, Shift the zoom (M0-AUDIT 620); a row's button held, its pan below */
        arr_wheel(d);
        return;
    }
    nh = c_held_steps(hs);
    if (nh) {                                           /* a step held: always its notes' length (7.2) */
        use_held();
        edit_steps(hs, nh, 1, d * (c_shift() ? FD_SUB : 2));
        return;
    }
    hp = held_page();
    if (hp >= 0) {
        for (i = 0; i < 16; i++)
            hs[i] = hp * 16 + i;
        C.step[hp].used = 1;
        edit_steps(hs, 16, 1, d * (c_shift() ? FD_SUB : 2));
        return;
    }
    if (c_loop_mode()) {                                /* the loop's length: a step a click, Shift a page (a strip's too: 255) */
        const fd_clip *c = c_clip();
        C.loop.used = 1;
        if (laning(c_lo())) {                            /* under LANES: the lane's own length, the chosen pad's or every lane's */
            const int own = T()->pad_sel & (FD_NLANE - 1), len = clampi(m_lane_len(c, own) + d * (c_shift() ? 16 : 1), 1, FD_LANE_MAX);
            lane_put_k(0, len, 1);
            loop_show();
            say("%s: %d steps", C.lane_all ? "Every lane" : c_pad_name(C.trk, own), len);
            return;
        }
        keep_once("LOOP LENGTH");
        clip(FC_CLIP_SPAN, -1, clampi(c->len + d * (c_shift() ? 16 : 1), 1, FD_NS - m_clip_start(c)), -1, 0);
        loop_pop();
        return;
    }
    if (C.tset)                                         /* the track's settings are its knobs': the wheel has no job there */
        return;
    if (c_spm() >= 0) {                                 /* SPECTRUM's marker on: the wheel moves it along the 32 bars, said as any change is (10.10) */
        int slot;
        basic_kind(t, &slot);
        C.spm = clampi(C.spm + d, 0, 31);
        spm_say(t, slot);
        return;
    }
    if (slice_held() >= 0) {                            /* an ELASTICAT's slice held: the wheel moves the line it starts at (docs/M0-AUDIT.md 128) */
        slice_line(slice_held(), d);
        return;
    }
    if (held_sx() >= 0) {                               /* a strip's button held: a return's pan, as a track's (263); the master has none (the arranger's third bank too: 620) */
        const int s2 = held_sx();
        C.trkb[s2].used = C.trkb[s2].held = 1;
        if (s2 == 2) {
            toast("NO PAN", "ON THE MASTER");
            say("NO PAN ON THE MASTER");
        } else {
            const fd_param *p = &dev_of(C.trk, DV_SMIX0 + s2)->par[1];
            const float nv = clampf(dev_get(C.trk, DV_SMIX0 + s2, 1) + (float)d * 0.02f, 0, 1);
            char num[16], unit[8], sp[64], lab[16];
            param(C.trk, DV_SMIX0 + s2, 1, nv, -2);
            par_text(p, nv, num, unit, sp);
            snprintf(lab, sizeof lab, "PAN %c", 'A' + s2);
            pop_text(lab, num, unit, nv);
            say("%s pan: %s%s", sx_name(s2), num, unit);
        }
        return;
    }
    ht = held_track();
    if (ht >= 0 && (C.mode == MODE_NOTE || c_arr())) {  /* a track button held: its pan (a row's in the arranger: 620) */
        const fd_param *p = &dev_of(ht, DV_MIX)->par[MX_PAN];
        char num[16], unit[8], sp[64], lab[16];
        C.trkb[ht % 4].used = C.trkb[ht % 4].held = 1;
        param(ht, DV_MIX, MX_PAN, clampf(P.t[ht].pan + (float)d * 0.02f, 0, 1), -1);
        par_text(p, P.t[ht].pan, num, unit, sp);
        snprintf(lab, sizeof lab, "PAN %d", ht + 1);
        pop_text(lab, num, unit, P.t[ht].pan);
        say("Track %d %s", ht + 1, sp);
        return;
    }
    if (c_sx_strip() >= 0 && C.sxin[c_sx_strip()]) {    /* a strip's chain, or an effect's pages in it (docs/mockups/move-screen 34 B) */
        sx_turn(c_sx_strip(), d);
        return;
    }
    if (0) {
        /* (Shift and the wheel walked a return's effect's pages before 227: inside the chain now) */
        const int bus = C.spg - SP_RA;
        const fd_dev *rd = m_return_dev(&P, bus);
        if (rd->npage > 1) {
            C.rpg[bus] = (uint8_t)clampi(c_ret_page(bus) + d, 0, rd->npage - 1);
            C.rstrip_until = C.now + 600u;              /* its pages, along the bottom for a moment, at either end too */
            say("Return %c, %s, %s, page %d of %d", 'A' + bus, rd->say, rd->page[C.rpg[bus]].name, C.rpg[bus] + 1, rd->npage);
        } else
            say("Return %c, %s has one page", 'A' + bus, rd->say);
        return;
    }
    if (C.mode == MODE_SESSION && !C.mixer) {           /* Session Mode's belt: ARRANGE, then SESSION and the mixer's pages (M0-AUDIT 620): ARRANGE waits for a press */
        const int was = C.sarr ? 0 : C.spg + 1, to = clampi(was + d, 0, SP_N);
        C.sbelt_until = C.now + 1100u;
        if (to != was) {
            C.sarr = to == 0, C.spg = to ? to - 1 : SP_CLIP;
            C.sbelt_off = (float)(22 * (to - was));
            if (C.sarr) say("Arrange. Press to open");
            else if (C.spg >= SP_RA) C.sxin[C.spg - SP_RA] = 0, sx_page_say(C.spg - SP_RA);
            else say("%s", SP_NAME[C.spg]);
        }
        return;
    }
    if (C.mode == MODE_SESSION || C.mixer) {            /* the mixer's pages: live as they reach the middle */
        const int was = C.spg;
        C.spg = clampi(C.spg + d, 0, SP_N - 1);
        C.sbelt_until = C.now + 1100u;
        if (was != C.spg) {
            C.sbelt_off = (float)(22 * (C.spg - was));
            if (C.spg >= SP_RA) C.sxin[C.spg - SP_RA] = 0, sx_page_say(C.spg - SP_RA);     /* "Return A. Mix, Delay, Equaliser" (227) */
            else say("%s", SP_NAME[C.spg]);
        }
        return;
    }
    if (C.trig_view || C.pads_view)
        return;
    if ((C.mapv == ML_MOD + 1 || C.mapv == ML_MAC + 1) && !c_shift()) {       /* mapping a modulator or a macro: the wheel walks the devices and the mapping stays; Shift, their pages */
        int ch[NCHAIN], n = c_chain(t, ch), at = 0, to;
        for (i = 0; i < n; i++)
            if (ch[i] == C.dev[t])
                at = i;
        to = at;
        do
            to += d > 0 ? 1 : -1;
        while (to >= 0 && to < n && (ch[to] == DV_MACS || ch[to] == DV_ADD || ch[to] == DV_MADD || ch[to] == DV_MODADD));
        if (to < 0 || to >= n)
            return;
        C.dev[t] = ch[to], C.indev[t] = 1;
        if (C.page[t][C.dev[t]] < 0)
            C.page[t][C.dev[t]] = 0;
        C.pname_until = C.now + 700u;
        say("%s", c_dev_say(t));
        return;
    }
    if (c_mfx_front(t, MZ_RAKE) && !c_shift()) {        /* RAKE: the wheel is the pick; Shift and the wheel, its pages */
        rake_push(d);
        return;
    }
    if (c_mfx_front(t, MZ_GRIII) && !c_shift()) {       /* GRIII: the voice its steps show; Shift and the wheel, its pages */
        C.gr_voice = (uint8_t)((C.gr_voice + (d > 0 ? 1 : 3)) & 3);
        gr_say(t, DV_MFX_SLOT(C.dev[t]));
        return;
    }
    if (c_macs() && c_shift()) {                        /* MACROS: Shift and the wheel, its pages */
        int n;
        const int was = c_mac_page(t, &n);
        C.page[t][DV_MACS] = clampi(was + d, 0, n - 1);
        C.pstrip_until = C.now + 600u, C.belt_until = 0;
        if (was != C.page[t][DV_MACS])
            say_view();
        return;
    }
    if (!C.indev[t]) {                                  /* the chain: the belt comes up and moves a box */
        int ch[NCHAIN], n = c_chain(t, ch), at = 1, to;
        const int slot = DV_INS_SLOT(C.dev[t]);
        for (i = 0; i < n; i++)
            if (ch[i] == C.dev[t])
                at = i;
        C.belt_until = C.now + 1100u;
        if (c_shift() && DV_MFX_SLOT(C.dev[t]) >= 0) { /* Shift on a MIDI effect: it moves among the MIDI effects, and the wheel with it */
            const int ms = DV_MFX_SLOT(C.dev[t]), nm = m_mfx_n(&P.t[t]);
            to = clampi(ms + d, 0, nm - 1);
            if (to != ms && cmd(FC_MIDI_FX, t, -1, 2, ms, to, 0)) {
                for (i = 0; i < FD_NMFX; i++)
                    C.page[t][DV_MFX1 + i] = 0;
                C.dev[t] = DV_MFX1 + to;
                C.belt_off = (float)(22 * (to - ms));
                say("%s, MIDI effect %d of %d", c_dev(t)->say, to + 1, nm);
            }
            return;
        }
        if (c_shift() && DV_MOD_SLOT(C.dev[t]) >= 0) { /* Shift on a modulator: it moves among the modulators, keeping what it moves (review B5) */
            const int ms = DV_MOD_SLOT(C.dev[t]), nm = m_mod_n(&P.t[t]);
            to = clampi(ms + d, 0, nm - 1);
            if (to != ms && cmd(FC_MOD, t, -1, 2, ms, to, 0)) {
                for (i = 0; i < FD_NMOD; i++)
                    C.page[t][DV_MOD1 + i] = 0;
                C.dev[t] = DV_MOD1 + to;
                C.belt_off = (float)(22 * (to - ms));
                say("%s, modulator %d of %d", c_dev_say(t), to + 1, nm);
            }
            return;
        }
        if (c_shift() && slot >= 0) {                   /* Shift: the effect itself moves along the chain, and the wheel with it */
            const int nfx = m_insert_n(&P.t[t]);
            to = clampi(slot + d, 0, nfx - 1);
            if (to != slot && cmd(FC_INSERT_MOVE, t, -1, slot, to, 0, 0)) {
                for (i = 0; i < FD_NINS; i++)
                    C.page[t][DV_OF_SLOT(i)] = 0;
                C.dev[t] = DV_OF_SLOT(to);
                C.belt_off = (float)(22 * (to - slot));
                say("%s, place %d of %d", c_dev(t)->say, to + 1, nfx);
            }
            return;
        }
        to = clampi(at + d, 0, n - 1);
        C.dev[t] = ch[to];
        if (to != at) {
            C.belt_off = (float)(22 * (to - at));
            say(c_dev_off(t, C.dev[t]) ? "%s, off" : "%s", c_dev_say(t));
        }
    } else {                                            /* inside a device: its pages, with no wrap */
        const fd_dev *dv = c_dev(t);
        const int was = C.page[t][C.dev[t]];
        if (C.set_wheel && (was + d > dv->npage - 1 || was + d < (dv->front ? -1 : 0))) {     /* WHEEL, ALL DEVICES: on to the next device's first page, or back to the last page of the one before; the chain's two ends stop it (33) */
            int ch[NCHAIN], n = c_chain(t, ch), at = -1, to;
            for (i = 0; i < n; i++)
                if (ch[i] == C.dev[t])
                    at = i;
            for (to = at + (d > 0 ? 1 : -1); at >= 0 && to >= 0 && to < n && (ch[to] == DV_MACS || ch[to] == DV_ADD || ch[to] == DV_MADD || ch[to] == DV_MODADD || c_dev_at(t, ch[to])->npage < 1); to += d > 0 ? 1 : -1)
                ;
            if (at >= 0 && to >= 0 && to < n) {
                C.dev[t] = ch[to], C.page[t][ch[to]] = d > 0 ? 0 : c_dev_at(t, ch[to])->npage - 1;
                C.pstrip_until = C.now + 600u, C.schead_until = C.now + 1500u, C.pname_until = C.now + 700u;
                say_view();
                return;
            }
        }
        C.page[t][C.dev[t]] = clampi(was + d, dv->front ? -1 : 0, dv->npage - 1);
        C.pstrip_until = C.now + 600u;                  /* the pages, along the bottom for a moment; at either end too, where the page stays */
        C.schead_until = C.now + 1500u;
        if (was != C.page[t][C.dev[t]]) {
            int k;
            C.pname_until = C.now + 700u;
            for (k = 0; k < 8; k++)                     /* a knob under the hand: show the page, then its card */
                if (C.touch[k])
                    C.pflash_until = C.now + 600u;
            say_view();
        }
    }
}

void wheel_press(void)
{
    const int t = C.trk;
    int k;
    C.toast_until = 0;
    if (slice_held() >= 0) {                            /* a slice held: its line back where the count puts it */
        slice_line(slice_held(), 0);
        return;
    }
    for (k = 0; k < 9 && !C.touch[k]; k++)
        ;
    if (k == 9 && C.pop != POP_LOOP)
        C.pop = POP_NONE;
    if (C.ov) {
        ov_press();
        return;
    }
    if (C.sampling) {
        sampling_hear();
        return;
    }
    if (C.mode == MODE_SESSION && !C.mixer && C.sarr && !c_arr()) {     /* ARRANGE on Session Mode's belt: in (M0-AUDIT 620, decided 2) */
        arr_enter();
        return;
    }
    if (c_arr() && arrn_press())                        /* RENDER: the track picked, it starts (805) */
        return;
    if (c_arr()) {                                      /* the arranger: the chosen item's notes, its list; Copy and Delete held, what is chosen (622) */
        arri_press();
        return;
    }
    if (c_mfx_front(t, MZ_RAKE)) {                      /* RAKE: stopped dead */
        rake_stop();
        return;
    }
    if (c_mfx_front(t, MZ_GRIII)) {                     /* GRIII: the chosen voice muted, or let play */
        gr_mute();
        return;
    }
    if (C.grab) {                                       /* Grab: onto the chosen pad, the sampler or the chosen clip */
        grab_go(c_radio(t) ? C.rx_stn & 7 : T()->pad_sel & (FD_NPAD - 1));
        return;
    }
    if (C.mapv && c_sx_strip() >= 0 && c_shift() && (C.mapv == ML_MAC + 1 || C.mapv == ML_RND + 1)) {     /* a strip's mapping: Shift and a press, macros or random sources (248) */
        map_enter(C.mapv == ML_MAC + 1 ? ML_RND : ML_MAC);
        return;
    }
    if (c_map_here() && !c_held_steps(0)) {             /* the mapping view: the next source; with Shift the one before (293) */
        map_next(c_shift() ? -1 : 1);
        return;
    }
    if (c_held_steps(0)) {                              /* a step held: the encoders go to TRIG, to BEND, and back (7.2, 809) */
        use_held();
        if (!C.trig_view) {
            C.trig_view = 1;
            say("Trig page");
        } else if (C.trig_view == 1 && c_lo() < FD_NT && c_nb_has(t))     /* pressed again: BEND, where the track's notes have a shape (809); and again: back */
            nb_open();
        else {
            C.trig_view = 0, nb_all();
            say_view();
        }
        return;
    }
    if (C.tset) {                                       /* the track's settings: a press is what can be kept of the track and brought back. A kit whole, with its
                                                           pads and effects; a synth's instrument (docs/M0-AUDIT.md 92) */
        C.trow_sx = 0;
        ov_open(OV_TRACK);                              /* (its name, a copy of it, its clips wiped, the track removed: docs/M0-AUDIT.md 99) */
        return;
    }
    if (c_sx_strip() >= 0 && C.copy.down && !C.ov) {    /* Copy + a press on a strip's effect: copied as a track's is, the same clipboard (264) */
        const int s2 = c_sx_strip(), b2 = C.sxsel[s2];
        C.copy.used = 1;
        if (C.sxin[s2] && b2 >= 1 && b2 <= m_sx_n(&P, s2))
            sx_dev_copy(s2, b2 - 1);
        else {
            toast("NOTHING", "TO COPY");
            say("Copy and a press of the wheel copies an effect. Mark one first");
        }
        return;
    }
    if (c_sx_strip() >= 0) {                            /* a strip: into its chain, an effect's pages, or the list of effects (227) */
        C.sbelt_until = 0;
        sx_press(c_sx_strip());
        return;
    }
    if (C.mode == MODE_SESSION || C.mixer || c_loop_mode() || C.trig_view || C.pads_view)
        return;
    if (!C.indev[t]) {
        const int dv = C.dev[t], slot = DV_INS_SLOT(dv);
        C.belt_until = 0;
        if (dv == DV_MACS) {                            /* the macros: a name for the one turned last, and how many there are */
            ov_open(OV_MACRO);
            return;
        }
        if (dv == DV_ADD) {                             /* the +: the effects there are, to put one here */
            C.fx_at = -1, trk_lists();                  /* (the track's, 284) */
            ov_open(OV_FX);
            return;
        }
        if (dv == DV_MADD) {                            /* the + before the sound: the MIDI effects there are */
            C.fx_at = -1;
            ov_open(OV_MFX);
            return;
        }
        if (dv == DV_MODADD) {                          /* the + past MIX: the modulators there are */
            C.fx_at = -1, C.mod_sx = 0;
            ov_open(OV_MOD);
            return;
        }
        if (DV_MOD_SLOT(dv) >= 0) {                     /* a modulator: copied, switched off, taken out, its list; else in, to its values */
            const int ms = DV_MOD_SLOT(dv);
            if (C.copy.down) { C.copy.used = 1; dev_copy(FD_PLACE_MOD + ms); return; }
            if (C.mute.down) { C.mute.used = 1; device_power(dv); return; }
            if (C.del.down) { C.del.used = 1; mod_remove(ms); return; }
            if (c_shift()) { C.fx_at = ms; ov_open(OV_MODOPT); return; }
        }
        if (DV_MFX_SLOT(dv) >= 0) {                     /* a MIDI effect: copied, switched off, taken out, its list; else in, to its values */
            const int ms = DV_MFX_SLOT(dv);
            if (C.copy.down) { C.copy.used = 1; dev_copy(FD_PLACE_MFX + ms); return; }
            if (C.mute.down) { C.mute.used = 1; device_power(dv); return; }
            if (C.del.down) { C.del.used = 1; mfx_remove(ms); return; }
            if (c_shift()) { C.fx_at = ms; ov_open(OV_MFXOPT); return; }
        }
        if (C.copy.down && (dv == DV_SOUND || slot >= 0)) {     /* Copy + a press: the device copied, to be pasted from a device's list */
            C.copy.used = 1;
            dev_copy(slot);
            return;
        }
        if (C.mute.down) {                              /* Mute + a press: the device switched off, or on again */
            C.mute.used = 1;
            device_power(dv);
            return;
        }
        if (dv == DV_SOUND && T()->type == TY_EMPTY) {  /* an empty track's place for an instrument: what it can be given */
            ov_open(OV_ADDI);
            return;
        }
        if (C.del.down && dv == DV_SOUND) {             /* Delete + a press on the instrument: taken out whole, the track left empty. Undo brings it back */
            char nm[16];
            C.del.used = 1;
            snprintf(nm, sizeof nm, "%s", T()->type == TY_KIT ? "KIT" : dev_of(t, DV_SOUND)->name);
            if (cmd(FC_TRACK_TYPE, t, -1, TY_EMPTY, 0, 0, 0)) {
                C.nlast[t] = 0;
                memset(C.page[t], 0, sizeof C.page[t]);
                msg(nm, "REMOVED");
            }
            return;
        }
        if (C.del.down) {                               /* Delete + a press: the effect taken out */
            fx_remove(slot);
            return;
        }
        if (c_shift() && slot >= 0) {                   /* Shift + a press: what can be done with this effect */
            C.fx_at = slot, C.fx_sx = 0;
            ov_open(OV_FXOPT);
            return;
        }
        if (c_shift() && dv == DV_SEQ && T()->type != TY_AUDIO) {   /* .. and on SEQ: the sequencers it can be swapped for */
            ov_open(OV_SEQ);
            return;
        }
        if (c_shift() && dv == DV_SOUND && (T()->type == TY_KIT || T()->type == TY_SYNTH || T()->type == TY_SAMPLER || T()->type == TY_AUDIO)) {    /* .. and on a sound: its sheet. A synth's presets; a kit's, with what the chosen pad can hold */
            ov_open(OV_SHEET);
            return;
        }
        C.indev[t] = 1;
        C.pname_until = C.now + 700u;
        say_view();
        return;
    }
    if (bk_press())                                     /* BRACKISH: NUDGE as it is let go, DICE as it is held, its list with Shift (760) */
        return;
    if (C.dev[t] == DV_MIX && C.page[t][DV_MIX] == 1) { /* ROUTES: the places its sound goes, or with the notes knob touched, its notes; several at once (docs/M0-AUDIT.md 137) */
        fd_target g;
        C.rt_notes = k < 8 && c_target(k, &g) && g.p->id == RT_NOTES;
        ov_open(OV_ROUTE);
        if (!C.ov_n) {
            C.ov = OV_NONE;
            say("No other track has an instrument to play its notes");
            return;
        }
        say("%s %s. The wheel walks them, a press or knob 1 puts one on or off. Back leaves", C.rt_notes ? "Its notes also play" : "Its sound goes to", C.rt_notes ? "these tracks" : "these places");
        return;
    }
    if (C.dev[t] == DV_SOUND && P.t[t].type == TY_SYNTH && P.t[t].engine == EN_QUARTET && C.page[t][DV_SOUND] >= 0
        && !strcmp(c_dev(t)->page[C.page[t][DV_SOUND] % c_dev(t)->npage].name, "PATCH")) {    /* QUARTET's PATCH page: a press, its sixteen cables as a list (docs/DEVICES-PLAN.md 5.2) */
        ov_open(OV_PATCH);
        say("Patch. %d cables. The wheel walks them, knob 1 sets the depth, a press chooses where one goes. Back leaves", QT_NCABLE);
        return;
    }
    if (C.dev[t] == DV_SOUND && P.t[t].type == TY_SYNTH && P.t[t].engine == EN_WAVES && C.page[t][DV_SOUND] >= 0
        && !strncmp(c_dev(t)->page[C.page[t][DV_SOUND] % c_dev(t)->npage].name, "OSC ", 4)) {  /* WAVES' OSC A or OSC B page: a press, the tables as a list (docs/DEVICES-PLAN.md 5.3) */
        C.fx_at = c_dev(t)->page[C.page[t][DV_SOUND] % c_dev(t)->npage].name[4] == 'B';
        ov_open(OV_WTAB);
        say("Table %c. %d tables, %s now. The wheel walks them, a press puts one on. Back leaves", C.fx_at ? 'B' : 'A', WV_NTAB, WV_TAB_NAME[C.ov_sel % WV_NTAB]);
        return;
    }
    if (basics_press(t))                                /* SCOPE: nothing; SPECTRUM: its marker on or off (10.10) */
        return;
    /* the front item: the sampler's sample. On a page a press does nothing: the wheel's turn already walks them */
    if (C.page[t][C.dev[t]] < 0 && is_zones(t) && C.del.down) {      /* ZONES' front: Delete + a press takes the chosen zone out; Shift + a press, its sheet */
        C.del.used = 1;
        zone_remove();
    } else if (C.page[t][C.dev[t]] < 0 && is_zones(t) && c_shift())
        ov_open(OV_SHEET);
    else if (C.page[t][C.dev[t]] < 0 && c_dev(t)->front && P.t[t].type == TY_SYNTH && P.t[t].engine == EN_TONE)
        lib_open(0, -1);                                /* FM TONE's front item: its sounds */
    else if (C.page[t][C.dev[t]] < 0 && c_dev(t)->front && P.t[t].type == TY_SYNTH && P.t[t].engine == EN_STRUM && DV_MFX_SLOT(C.dev[t]) < 0)
        strum_say(t);                                   /* STRUM's front: its chord, string by string */
    else if (C.page[t][C.dev[t]] < 0 && c_dev(t)->front && DV_MFX_SLOT(C.dev[t]) < 0)     /* an ARP's front: its steps are the step buttons */
        ov_open(OV_BROWSE);
}

/* SCOPE and SPECTRUM on the Move (docs/DEVICES-PLAN.md 10.10, replacing 10.8): the wheel's quick click is no "speak this"
 * key; speech is the global screen reader setting alone. On SPECTRUM it turns the marker on and off; on SCOPE it does
 * nothing. The marker is on while it is on the device it was turned on at; leaving the device lets it go */
static int basic_kind(int t, int *slot)
{
    const int sl = DV_INS_SLOT(C.dev[t]);
    if (slot) *slot = sl;
    return C.indev[t] && sl >= 0 ? P.t[t].ins[sl] : -1;
}
int c_spm(void)                                         /* the marker's bar, or -1: for the screen */
{
    if (C.spm >= 0 && (C.trk != C.spm_t || C.dev[C.trk] != C.spm_dv || basic_kind(C.trk, 0) != IN_SPECTRUM))
        C.spm = -1;
    return C.spm;
}
static void spm_say(int t, int slot)                    /* the marked bar: its frequency, note and level */
{
    const float *v = x_spectrum_view(t, slot, 32);
    char nn[8];
    float f, db;
    int midi;
    if (!v)
        return;
    f = v[6 + C.spm], db = v[6 + 32 + C.spm];
    midi = (int)lroundf(69.0f + 12.0f * log2f((f > 1 ? f : 1) / 440.0f));
    m_note_name(midi < 0 ? 0 : midi > 127 ? 127 : midi, nn);
    if (f >= 1000)
        say("%.1f kilohertz, %s, %.0f dB", (double)(f / 1000), nn, (double)db);
    else
        say("%.0f hertz, %s, %.0f dB", (double)f, nn, (double)db);
}
static int basics_press(int t)                          /* 1: the press was SCOPE's or SPECTRUM's */
{
    int slot;
    const int kind = basic_kind(t, &slot);
    if (kind == IN_SCOPE)                               /* SCOPE: the quick click does nothing (10.10) */
        return 1;
    if (kind == IN_SPECTRUM) {
        if (c_spm() >= 0) {
            C.spm = -1;
            say("Marker off");
        } else {
            const float *v = x_spectrum_view(t, slot, 32);
            int i, best = 0;
            for (i = 1; v && i < 32; i++)               /* it starts on the loudest bar */
                if (v[6 + 32 + i] > v[6 + 32 + best]) best = i;
            C.spm = best, C.spm_t = t, C.spm_dv = C.dev[t];
            say("Marker");
            spm_say(t, slot);
        }
        return 1;
    }
    return 0;
}

void back_click(void)
{
    const int t = C.trk;
    if (rx_busy()) { rx_scene_back(); return; }         /* a scene plays for a station: called off (808) */
    if (C.ov == OV_BROWSE) { br_back(); return; }
    if (rx_list_back()) return;                         /* the scenes for one: back to its list */
    if (!C.ov && arr_back()) return;                    /* the arranger: one thing at a time, then out to SESSION (M0-AUDIT 620) */
    if (C.mapv && !C.ov && c_sx_strip() >= 0) {        /* a strip's mapping: Back ends it first, as a track's (248) */
        C.mapv = 0;
        say_view();
        return;
    }
    if (c_sx_trig() && !C.ov) {                         /* a strip's Trig page: Back closes it first, as a track's (256) */
        C.trig_view = 0;
        say_view();
        return;
    }
    if (sx_back()) return;                              /* a strip's chain or an effect's pages: out one level (227) */
    if (C.ov == OV_PAGES && C.pl_pin) { pl_close(); return; }      /* pinned: closed where it is (each press went there already) */
    if (!C.ov && c_spm() >= 0) { C.spm = -1; say("Marker off"); return; }     /* SPECTRUM's marker: Back turns it off (10.8) */
    if (C.ov == OV_LIB && C.lib_conv) {                 /* another kind's rack asked about: no, and the list stays (docs/DEVICES-PLAN.md 7.4) */
        C.lib_conv = 0;
        toast("NOT DONE", "");
        say("Not converted. Track %d stays %s", C.trk + 1, T()->type == TY_SYNTH ? "a synth" : "a kit");
        return;
    }
    if (C.ov == OV_NAME) {                              /* a name being written: out, with nothing kept (Delete takes a letter away) */
        C.ov = OV_NONE;
        toast("NOT", "SAVED");
        say("Left. Nothing was saved");
        return;
    }
    if (C.ov == OV_PATCH && C.ov_edit) {                /* a cable's FROM or TO: back to the cables */
        pt_stage(0, C.fx_at);
        pt_say_cable(C.ov_sel);
        return;
    }
    if (C.ov == OV_PADFN && C.ov_edit) {                /* out of the level's row first */
        C.ov_edit = 0;
        padfn_say(1);
        return;
    }
    if (C.ov == OV_LAYOUT) {                            /* the pads as they were laid out before the list opened */
        lay_back();
        C.ov = OV_NONE;
        say_view();
        return;
    }
    if (C.ov) C.ov = OV_NONE;
    else if (C.sampling) { sampling_leave(); return; }
    else if (C.grab) { grab_leave(); return; }
    else if (C.mapv) C.mapv = 0;
    else if (C.tset) C.tset = 0;
    else if (C.mixer) {
        C.mixer = 0, C.mixbank = 0;                     /* (and its second bank: the button is itself again, 34 C) */
        if (C.mix_from)                                 /* opened from Session Mode: back to its clips (docs/mockups/move-screen 31) */
            C.mode = MODE_SESSION, C.spg = SP_CLIP, C.mix_from = 0;
    }
    else if (C.trig_view) C.trig_view = 0;
    else if (C.pads_view) C.pads_view = 0;
    else if (C.loop_latch) C.loop_latch = 0;
    else if (C.cb_armed || C.ccb_wait || C.cb_mark[0] | C.cb_mark[1] | C.cb_mark[2] | C.cb_mark[3] | C.cb_mark[4] | C.cb_mark[5] | C.cb_mark[6] | C.cb_mark[7])
        marks_clear(), C.ccb_wait = 0;                  /* (a clip's paste waiting too: its mark goes, the clipboard stays, docs/BETA19-SPEC.md 2) */
    else if (C.mode == MODE_NOTE && C.indev[t]) C.indev[t] = 0;
    else return;
    say_view();
}

void home(void)
{
    if (C.ov == OV_LAYOUT)
        lay_back();
    C.ov = OV_NONE, C.mixer = 0, C.mix_from = 0, C.trig_view = 0, C.pads_view = 0, C.tset = 0, C.loop_latch = 0, C.mapv = C.grab = 0;
    C.indev[C.trk] = 0;
    if (C.sampling)
        sampling_leave();
    marks_clear();
    say_view();
}

/* Shift + Left and Right in Note Mode: the track's clip before or after the chosen one, of those that hold something,
 * with no visit to Session Mode (docs/M0-AUDIT.md 98). Chosen at once; and while the track is playing a clip it starts
 * at the coming bar, as a pad in Session Mode starts it */
int lo_has(int lo, int c) { return lo >= FD_NT ? !m_clip_empty(&P.sclip[(lo - FD_NT) % 3][c & (FD_NC - 1)]) : c_clip_has(lo, c); }
int lo_clip(int lo) { return lo >= FD_NT ? Q.sx[(lo - FD_NT) % 3].clip : Q.tr[lo].clip; }     /* the clip a lane owner plays, -1 none (310) */
/* the lane owner plays clip c and c holds something, or it is a track recording into c (Record on, the track armed: q_armed, the
 * engine's own answer). Every head sits on its chosen clip once the transport runs, an empty one too (a strip's from the start,
 * q_sx_home), and plays nothing there (BETA-18-REVIEW-3 U1, docs/M0-AUDIT.md 324); a track recording into an empty clip plays it (338) */
int lo_plays(int lo, int c) { return c >= 0 && lo_clip(lo) == c && ((lo < FD_NT ? c_clip_full(lo, c) : lo_has(lo, c)) || (lo < FD_NT && Q.rec && q_armed(lo))); }
static int lo_playing(int lo) { return lo_clip(lo) >= 0; }
static void clip_step(int d)                            /* Shift + Left/Right: the lane owner's clip before or after, a track's or a strip's (259) */
{
    const int t = c_lo(), was = t < FD_NT && c_oclip(t) >= 0 ? P.t[t].clip_sel : c_lo_sel(t);
    int i;
    if (c_oclip(t) >= 0)
        oc_none();                                 /* (an own clip opened from the arranger: back among the session's, 622) */
    for (i = was + d; i >= 0 && i < FD_NC; i += d)
        if (lo_has(t, i))
            break;
    C.pop = POP_CLIP, C.pop_until = C.now + 1200u;
    if (i < 0 || i >= FD_NC) {
        say("Clip %d, the %s", was + 1, d > 0 ? "last" : "first");
        return;
    }
    cmd(FC_LAUNCH, t, i, 4, 0, 0, 0);                   /* chosen, and played in its place if one plays: a strip's by the track's launch on its address (275) */
    if (Q.playing && lo_playing(t))
        cmd(FC_LAUNCH, t, i, 2, 0, 0, 0);
    if (C.spage[t] >= c_clip()->pages)
        C.spage[t] = c_clip()->pages > 0 ? c_clip()->pages - 1 : 0;
    C.ghost = 0;
    say(Q.playing && lo_playing(t) ? "Clip %d queued" : "Clip %d", i + 1);
}

void arrows(int d)
{
    const int t = c_lo();                               /* (the lane owner's pages: a strip's by the track's code, 259) */
    int hs[16], nh = c_held_steps(hs), hp = held_page(), i;
    if (C.ov)
        return;
    if (c_arr()) {                                      /* the arranger: a screenful back or on; Shift, the song's start or end (M0-AUDIT 620) */
        arr_arrows(d);
        return;
    }
    if (nh) {                                           /* a step held: nudged (a strip's too, 256) */
        use_held();
        edit_steps(hs, nh, 3, d * (c_shift() ? 6 : 1));
        return;
    }
    if (hp >= 0) {
        for (i = 0; i < 16; i++)
            hs[i] = hp * 16 + i;
        C.step[hp].used = 1;
        edit_steps(hs, 16, 3, d * (c_shift() ? 6 : 1));
        return;
    }
    if (C.mode == MODE_SESSION && c_cols_sx()) {        /* the columns show the returns and the master: the chosen one of them moves, said as a track's is; the hidden track
                                                         * stays (BETA-18-REVIEW-2 S3, docs/M0-AUDIT.md 312) */
        C.strk = clampi(C.strk + d, 0, 2);
        sx_page_say(C.strk);
        return;
    }
    if (C.mode == MODE_SESSION) {
        C.trk = clampi(C.trk + d, 0, FD_NT - 1), C.bank = C.trk / 4;     /* (the tracks', whatever page is shown) */
        say("Track %d, %s", C.trk + 1, T()->name);
        return;
    }
    if (C.back.down) {                                  /* Back + Left and Right: the first page, the last */
        C.back.used = 1;
        page_show(d < 0 ? 0 : c_clip()->pages - 1);
    } else if (c_shift()) {
        clip_step(d);
        return;
    } else if (C.spage[t] + d >= 0 && C.spage[t] + d < FD_NPAGE)
        page_show(C.spage[t] + d);
    C.ghost = C.spage[t] >= c_clip()->pages;
    shown("PAGE", C.spage[t] + 1, C.ghost ? "NEW" : "");
    C.toast_until = C.now + 600u;                       /* (shorter than a message: the page's steps are what was asked for) */
}

void plus_minus(int d)
{
    const fd_track *t = T();
    int hs[16], nh = c_held_steps(hs), hp = held_page(), i;
    char num[16];
    if (C.ov && C.ov != OV_LAYOUT)                      /* (the pads are played while their layout is chosen: so are these) */
        return;
    if (c_arr() && !C.ov) {                             /* the arranger: the rows' three banks (M0-AUDIT 620) */
        arr_plus_minus(d);
        return;
    }
    if (nh) {
        use_held();
        edit_steps(hs, nh, 2, d * (c_shift() ? 12 : 1));
        return;
    }
    if (hp >= 0) {
        for (i = 0; i < 16; i++)
            hs[i] = hp * 16 + i;
        C.step[hp].used = 1;
        edit_steps(hs, 16, 2, d * (c_shift() ? 12 : 1));
        return;
    }
    if (c_lo() >= FD_NT && C.mode == MODE_NOTE) {       /* among the returns: no pads, so no octave and no bank to move (260) */
        lo_refuse(d > 0 ? "NO OCTAVE UP" : "NO OCTAVE DOWN", "It has no pads to play");
        return;
    }
    if (C.mode == MODE_SESSION) {                       /* the scenes shown: Plus is up the list */
        C.scene_top = clampi(C.scene_top - d * (c_shift() ? 4 : 1), 0, FD_NC - 4);
        say("Scenes %d to %d", C.scene_top + 1, C.scene_top + 4);
        return;
    }
    if (m_kit_pitch(t) && !c_shift() && !c_loop_mode() && !C.sampling) {    /* a kit in PITCHES: Plus and Minus move the sixteen pitches an octave, as on a Move drum
                                                                              kit's 16 Pitches. With Shift they are the banks, as in the other layouts */
        const int was = C.pbase[C.trk], to = clampi(was + 12 * d, -48, 24);
        char a[8], b[8];
        C.pbase[C.trk] = (int8_t)to;
        snprintf(a, sizeof a, "%+d", to), snprintf(b, sizeof b, "%+d", to + 15);
        if (to == was) msg("PITCHES", d > 0 ? "THE HIGHEST" : "THE LOWEST");
        else {
            pop_text("PITCHES", a, "", (float)(to + 48) / 72.0f);
            say("Pitches, %s to %s semitones", a, b);
        }
        return;
    }
    if (t->type == TY_KIT && !c_loop_mode() && !C.sampling) {      /* a kit: Plus and Minus are its two banks. The chosen pad goes to the same
                                                           place in the other bank, so the left sixteen, the page's rack and the
                                                           words all follow from one thing (docs/M0-AUDIT.md 50) */
        const int pad = t->pad_sel & (FD_NPAD - 1), to = d > 0 ? pad | 16 : pad & 15;
        if (to == pad) {
            msg(d > 0 ? "BANK 2" : "BANK 1", d > 0 ? "THE LAST" : "THE FIRST");
            return;
        }
        cmd(FC_PAD_SELECT, C.trk, -1, to, 0, 0, 0);
        pop_text("BANK", to & 16 ? "2" : "1", "", to & 16 ? 1.0f : 0.0f);
        say("Bank %d, pads %d to %d. Pad %d, %s", (to >> 4) + 1, (to & 16) + 1, (to & 16) + 16, to + 1, c_pad_name(C.trk, to));
        return;
    }
    if (t->type == TY_KIT || c_loop_mode())
        return;
    param(C.trk, DV_PADS, PD_OCT, (float)clampi(t->oct + d, -3, 4), -1);
    snprintf(num, sizeof num, "%+d", t->oct);
    C.pop = POP_ENC, C.pop_enc = ENC_OCT, C.pop_until = C.now + 1000u;      /* the card the pads' page shows for its octave knob */
    say("Octave %s", num);
}
