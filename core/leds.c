/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* The lights (docs/DESIGN.md 3.2): a function from the focus record, the model and the transport to a colour a
 * control, sent only where it changed (app.c). A control with nothing to do is dark (rules R1, R3, R4). */
#include <math.h>
#include <string.h>

#include "ctl.h"
#include "strum.h"
#include "evil.h"
#include "brackish.h"
#include "badrec.h"

static uint8_t white(int on) { return (uint8_t)(on ? 124 : 16); }

/* STRUM's pads (docs/DEVICES-PLAN.md 5.4). The strings: its track's colour, white as one rings or is held, dark where
 * the chord leaves a string out; MUTE ALL red, STRUM ALL light grey (white while held). The chords: the one fretted
 * white, the triads its colour, the sevenths blue, the sus amber; OPEN green, the capo grey (light when it is on) */
static uint8_t strum_led(int t, int pad)
{
    const fd_track *k = &P.t[t];
    const int r = pad / 8, col = pad % 8;
    if (!r) {
        static float v[ST_VIEW];
        static uint32_t at;
        const int s = col - 1;
        if (col == 0)
            return C.padpitch[pad] >= 0 ? C_WHITE : C_RED;
        if (col == 7)
            return C.padpitch[pad] >= 0 ? C_WHITE : C_LGREY;
        if (at != C.now)                                /* (the picture read once a pass over the pads) */
            st_view(t, v), at = C.now;
        if (s >= st_strings((int)lroundf(k->synth[ST_TUNING])))
            return C_OFF;
        if (C.padpitch[pad] >= 0 || (v[1 + ST_NS + s * ST_VSTR] >= 0 && v[1 + ST_NS + s * ST_VSTR + 2] > 0.02f))
            return C_WHITE;
        return v[1 + s] < 0 ? C_DGREY : m_track_col(t);
    }
    {
        const int ch = c_strum_pad(t, pad), now = (int)lroundf(k->synth[ST_CHORD]);
        if (ch == SPAD_OPEN)
            return now == 0 ? C_WHITE : C_GREEN;
        if (ch == SPAD_UP || ch == SPAD_DOWN)
            return k->synth[ST_CAPO] > 0.5f ? C_LGREY : C_GREY;
        if (ch == now)
            return C_WHITE;
        return r == 1 ? m_track_col(t) : r == 2 ? C_BLUE : C_AMBER;
    }
}
/* BRACKISH's pads (docs/BRACKISH-SPEC.md 7.4, docs/M0-AUDIT.md 760), a column a tank. The bottom row its note: the track's
 * colour, dim; bright while the tank rings; white while it is held. The rows above, shaken, fed and dropped, have a colour
 * each that no palette has (tank_rgb), and are white while they are pressed. A step held: what is on it, white */
static int tank_white(int t, int pad)
{
    const int pitch = c_pad_pitch(t, pad);
    int hs[16], idx[FD_CHORD], n, i;
    if (C.padpitch[pad] >= 0)
        return 1;
    if (!c_held_steps(hs))
        return 0;
    n = m_step_notes(c_clip(), hs[0], idx);
    for (i = 0; i < n && c_clip()->n[idx[i]].pitch != pitch; i++)
        ;
    return i < n;
}
static uint8_t tank_led(int t, int pad)
{
    static float loud[BK_NT], held[BK_NT];
    static uint32_t at;
    int i;
    if (at != C.now) {                                  /* (its numbers read once a pass over the pads) */
        const float *v = c_bk_view(t);
        for (i = 0; i < BK_NT; i++)
            held[i] = v ? v[BKV_TANKS + i * BK_VBRIEF + 1] : 0, loud[i] = v ? v[BKV_TANKS + i * BK_VBRIEF + 2] : 0;
        at = C.now;
    }
    if (pad > 7)
        return C_WHITE;
    return c_pad_pitch(t, pad) < 0 ? C_OFF : tank_white(t, pad) || held[pad] > 0 ? C_WHITE : loud[pad] > 0.01f ? m_track_col(t) : m_track_dim(t);
}
static int tank_rgb(int pad, int rgb[3])
{
    static const uint8_t ROW[3][3] = { { 48, 19, 33 }, { 48, 24, 8 }, { 48, 42, 9 } };      /* SHAKE, FEED, DROP */
    int i;
    if ((C.ov && C.ov != OV_LAYOUT) || C.sampling || C.grab || C.mode != MODE_NOTE || c_loop_mode() || !c_tanks(C.trk) || pad < 8 || tank_white(C.trk, pad))
        return 0;
    for (i = 0; i < 3; i++)
        rgb[i] = ROW[pad / 8 - 1][i];
    return 1;
}
/* BAD RECEPTION's pads (docs/M0-AUDIT.md 808), a column a station, in its track's colour; one that is only a gap in the air is dark. From the top: tuned to, bright on
 * the station whose tune is heard; its beat, brighter on the one heard, and each lit up as it is struck; its bits, bright while they are let in; and the
 * kept moments, green, dark where there is none. White while it is held, and where a step held has it. While a station is chosen for a sound, its columns alone */
static int radio_rgb(int pad, int rgb[3])
{
    static const uint8_t GREEN[3] = { 75, 210, 107 };
    static float st[RX_NS], hit[RX_NS], who[3], lost;
    static uint32_t at;
    const int t = C.trk, r = pad / 8, k = pad % 8;
    const uint8_t *c = r ? m_track_rgb(k) : GREEN;
    int i, f;
    if (c_rx_scene(&i, &f)) {                           /* a scene plays for a station: its column red, as what is recorded into is */
        rgb[0] = k == (C.rx_stn & 7) ? 255 : 0, rgb[1] = rgb[2] = 0;
        return 1;
    }
    if (c_rx_columns() && !C.sampling) {                /* a station's list, the sounds for it, Grab: every pad is its column's station, the one they are about white */
        c = m_track_rgb(k);
        for (i = 0; i < 3; i++)
            rgb[i] = k == (C.rx_stn & 7) ? 255 : c[i] * 110 / 256;
        return 1;
    }
    if ((C.ov && C.ov != OV_LAYOUT) || C.sampling || C.grab || C.mode != MODE_NOTE || c_loop_mode() || !c_radio_pads(t))
        return 0;
    if (at != C.now) {                                  /* (its numbers read once a pass over the pads) */
        const float *v = c_rx_view(t);
        for (i = 0; i < RX_NS; i++)
            st[i] = v ? v[RXV_ST + i] : 0, hit[i] = v ? v[RXV_HITS + i] : 0;
        lost = v ? v[RXV_LOST] : 1, who[2] = v ? v[RXV_M] : -1, who[1] = v ? v[RXV_R] : -1, who[0] = v ? v[RXV_C] : -1;
        at = C.now;
    }
    if (r ? tank_white(t, pad) : C.rx_pad == pad + 1) {
        rgb[0] = rgb[1] = rgb[2] = 255;
        return 1;
    }
    if (!r) f = c_rx_kept(t, k, 0, 0) ? 90 : 0;         /* (of 256) */
    else if ((int)st[k] >= RXS_SELF) f = 0;
    else f = lost > 0 || (int)who[r - 1] != k ? 40 : r == 2 ? 110 : 256;
    if (r == 2 && f && hit[k] > 0.35f) f = 256;
    for (i = 0; i < 3; i++)
        rgb[i] = c[i] * f / 256;
    return 1;
}
/* the page list (docs/mockups/move-screen 24): the mark white; a device there dim grey, a page in the track's colour, dim */
static void pages_led(int pad)
{
    if (C.pl_mix == 2) {                                /* the strip view's (34 D): its chain on the top row, the marked box's pages below; the mark white */
        const int col = pad % 8, r = pad / 8, pg = (2 - r) * 8 + col;
        if (r == 3 ? col == c_sx_pl_col(C.strk, C.pl_sx) : pg == C.pl_pg) led_rgb(0, N_PAD0 + pad, 255, 255, 255);     /* (MIX last: 241) */
        else if (r == 3 ? col < c_sx_pl_n(C.strk) : pg < c_sv_npage()) led_rgb(0, N_PAD0 + pad, 40, 40, 40);
        else led_rgb(0, N_PAD0 + pad, 0, 0, 0);
        return;
    }
    if (C.pl_mix) {                                     /* the mixer's (29): the mark white, its pages dim grey, CLIP and a return's pages the chosen track's colour, dim */
        const int col = pad % 8, r = pad / 8, st = c_mx_strip();
        const uint8_t *c = m_track_rgb(C.trk);
        if ((r == 3 && col + 1 == C.pl_dv) || (r == 2 && st >= 0 && col == c_sx_pl_col(st, C.pl_sx)) || (r == 1 && st >= 0 && C.pl_sx >= 1 && col == C.pl_pg)) led_rgb(0, N_PAD0 + pad, 255, 255, 255);
        else if (r == 3) led_rgb(0, N_PAD0 + pad, 40, 40, 40);
        else if ((r == 2 && st >= 0 && col < c_sx_pl_n(st)) || (r == 1 && st >= 0 && col < c_mx_npage())) led_rgb(0, N_PAD0 + pad, c[0] * 80 / 256, c[1] * 80 / 256, c[2] * 80 / 256);
        else led_rgb(0, N_PAD0 + pad, 0, 0, 0);
        return;
    }
    const int col = pad % 8, r = pad / 8, pg = (2 - r) * 8 + col, there = r == 3 ? c_pl_place(col) >= 0 : pg < c_pl_npage(C.pl_t, C.pl_dv);
    const uint8_t *c = m_track_rgb(C.pl_t);
    if (r == 3 ? col == c_pl_row() : pg == C.pl_pg) led_rgb(0, N_PAD0 + pad, 255, 255, 255);
    else if (!there) led_rgb(0, N_PAD0 + pad, 0, 0, 0);
    else if (r == 3) led_rgb(0, N_PAD0 + pad, 40, 40, 40);
    else led_rgb(0, N_PAD0 + pad, c[0] * 80 / 256, c[1] * 80 / 256, c[2] * 80 / 256);
}
/* The lane owner's colour (255): the Loop pads and page keys say LC_COL or LC_DIM, and lo_send lights them in the
 * chosen track's colour, or a strip's own (the page's, part 36, at half, as its steps are: 236) */
#define LC_COL 250
#define LC_DIM 251
#define LC_EMPTY 252                                    /* an empty step inside the loop: the track's own colour, exact, at STEP_EMPTY_F (docs/BETA19-SPEC.md 3, 539) */
/* the level of an empty step inside the loop, of 256: the kit's pad not heard (kit_pad_rgb's 20). One place, to be tuned once the owner has seen it */
#define STEP_EMPTY_F 20
static const uint8_t SX_RGB[3][3] = { { 61, 82, 108 }, { 89, 78, 122 }, { 117, 115, 106 } };     /* A #7AA5D8, B #B29CF5, the MASTER #EAE6D4, at half */
static void lo_send(int n, int v)
{
    const int lo = c_lo();
    if (v == LC_EMPTY && lo < FD_NT) {                  /* (exact RGB, as the strips' steps are: the palette's dim entries read as off on the step buttons) */
        const uint8_t *k = m_track_rgb(C.trk);
        led_rgb(0, n, k[0] * STEP_EMPTY_F / 256, k[1] * STEP_EMPTY_F / 256, k[2] * STEP_EMPTY_F / 256);
        return;
    }
    if (v == LC_EMPTY)                                  /* a strip's: its own dim, as before */
        v = LC_DIM;
    if (v == LC_COL || v == LC_DIM) {
        if (lo >= FD_NT) {
            const uint8_t *k = SX_RGB[(lo - FD_NT) % 3];
            const int d = v == LC_DIM ? 5 : 1;
            led_rgb(0, n, k[0] / d, k[1] / d, k[2] / d);
            return;
        }
        v = v == LC_COL ? m_track_col(C.trk) : m_track_dim(C.trk);
    }
    led_send(0, n, v);
}
static uint8_t pad_led(int pad, int blink)
{
    const int t = C.trk, r = pad / 8, col = pad % 8;
    const fd_track *k = &P.t[t];
    const fd_clip *c = c_clip();
    int pitch, hs[16], nh, idx[FD_CHORD], n, i;
    if (C.ov && C.ov != OV_LAYOUT && !(C.ov == OV_LIB && C.lib_kit))      /* (the pads stay pads while their layout is chosen, and while a kit is tried on them) */
        return C_OFF;
    if (C.grab) {                                       /* Grab: a kit's pads can each take the bars, the chosen one white; on any other track every pad does */
        const int kp = c_pad_pitch(t, pad) - 36;
        if (k->type != TY_KIT)
            return C_PINK;
        if (kp < 0 || kp >= FD_NPAD)
            return C_OFF;
        return kp == (k->pad_sel & (FD_NPAD - 1)) ? C_WHITE : C_PINK;
    }
    if (C.sampling) {                                   /* Sampling Mode: the left sixteen are the track's clips, pink: each can take a
                                                           recording. The chosen one is white; the one being recorded into is red,
                                                           pulsing while it waits for its bar. The right sixteen have no job */
        const int sc = c_samp_clip(pad);
        const fd_rec *q = rc_get();
        if (k->type == TY_KIT) {                        /* a kit: each of its pads can take a recording; the one taking it is red, the chosen one white */
            const int kp = c_pad_pitch(t, pad) - 36;
            if (kp < 0 || kp >= FD_NPAD)
                return C_OFF;
            if (c_rec_busy() && q->t == t && q->slot == kp)
                return C_RED;
            return kp == (k->pad_sel & (FD_NPAD - 1)) ? C_WHITE : C_PINK;
        }
        if (sc < 0)
            return C_OFF;
        if (c_rec_busy() && q->t == t && q->c == sc)
            return q->state == RC_WAIT ? (blink ? C_RED : C_DRED) : C_RED;
        return sc == k->clip_sel ? C_WHITE : C_PINK;
    }
    if (C.mode == MODE_SESSION) {
        const int tt = col, sc = C.scene_top + 3 - r;
        const fd_play *p = &Q.tr[tt];
        const int used = c_clip_has(tt, sc);
        if (C.ccb_has && C.ccb_t == tt && C.ccb_c == sc && (C.copy.down || C.ccb_wait))     /* (and while its paste waits: docs/BETA19-SPEC.md 2, 538) */
            return blink ? C_WHITE : m_track_col(tt);
        if (Q.playing && p->queued == sc)
            return blink ? C_GREEN : C_DGREEN;                          /* queued: pulsing green */
        if (Q.playing && p->clip == sc && q_rec_clip(tt) == sc)
            return C_RED;                                               /* a new clip being recorded (REC_CLIP), from its start until it ends (docs/BETA19-SPEC.md 1, 538) */
        if (Q.playing && p->clip == sc && p->queued != -1)
            return blink ? m_track_col(tt) : m_track_dim(tt);         /* about to stop */
        if (p->clip == sc && used && (P.afol >> tt & 1))     /* its track follows its arrangement: blue, coming and going, while the arranger plays it; the clock stopped, as at rest, for the
                                                                timeline says what Play starts (566: the page's blue edge) */
            return Q.playing && blink ? C_BLUE : m_track_col(tt);
        if (p->clip == sc && used)
            return Q.playing ? (blink ? C_WHITE : m_track_col(tt)) : C_WHITE;
        if (used)
            return m_track_col(tt);
        return P.t[tt].clip_sel == sc && tt == t ? C_DGREY : C_OFF;
    }
    if (c_loop_mode() && c_laning(c_lo())) {            /* a kit under LANES: the pads are the lane's own length, speed and direction (docs/M0-AUDIT.md 92) */
        const fd_lane *ln = &c->lane[k->pad_sel & (FD_NLANE - 1)];
        const int len = m_lane_len(c, k->pad_sel & (FD_NLANE - 1)), sp = ln->speed ? ln->speed - 1 : c->speed, dir = ln->dir ? ln->dir - 1 : c->dir;
        if (r <= 1) {
            const int kk = C.spage[t] * 16 + (1 - r) * 8 + col + 1, has = c_step_on(t, c, kk - 1);
            /* a pad a step of the page shown: bright where the step holds a note, so the length is set against
             * what is written (the owner, docs/M0-AUDIT.md 96); the lane's last step white; past it grey */
            return kk == len ? C_WHITE : kk < len ? (has ? m_track_col(t) : m_track_dim(t)) : has ? C_LGREY : C_DGREY;
        }
        if (r == 2)
            return col == sp ? C_WHITE : C_BLUE;
        if (col < DIR_N)
            return col == dir ? C_WHITE : C_AMBER;
        if (col == 4 || col == 5)                       /* whom they set: one lane, or all */
            return (col == 5) == (C.lane_all != 0) ? C_WHITE : C_DGREY;
        return col == 6 + c->feel ? C_WHITE : C_BLUE;
    }
    if (c_loop_mode()) {                                /* (the lane owner's: a strip's too, 255) */
        if (r <= 1) {
            const int kk = (1 - r) * 8 + col + 1, ll = m_clip_lastlen(c);
            if (c->feel && (kk - 1) % 4 == 3)
                return C_OFF;
            {
                const int has = c_step_on(c_lo(), c, m_clip_end(c) * 16 + kk - 1);      /* (the last page's steps: bright where one holds a note) */
                return kk == ll ? C_WHITE : kk < ll ? (has ? LC_COL : LC_DIM) : has ? C_LGREY : C_DGREY;
            }
        }
        if (r == 2)
            return col == c->speed ? C_WHITE : C_BLUE;
        if (col < DIR_N)                                /* the clip's direction */
            return col == c->dir ? C_WHITE : C_AMBER;
        return col == 6 + c->feel ? C_WHITE : col >= 6 ? C_BLUE : C_OFF;
    }
    if (k->type == TY_SYNTH && k->engine == EN_STRUM && k->layout == LY_STRUM)
        return strum_led(t, pad);
    if (c_tanks(t))
        return tank_led(t, pad);
    if (c_radio_pads(t))                                /* (its true colours: radio_rgb) */
        return C_OFF;
    pitch = c_pad_pitch(t, pad);
    if (pitch < 0)
        return C_OFF;
    if (C.padpitch[pad] >= 0)
        return C_WHITE;
    nh = c_held_steps(hs);
    if (nh) {                                           /* a held step shows its notes in white */
        n = m_step_notes(c, hs[0], idx);
        for (i = 0; i < n; i++)
            if (c->n[idx[i]].pitch == pitch && (k->type != TY_KIT || col < 4 || m_kit_both(k)))
                return C_WHITE;
    }
    if (k->type != TY_KIT && c_mfx_front(t, MZ_HSCOPE)) {      /* HARMONOSCOPE's front: the chord's notes, the root white (docs/HARMONOSCOPE.md) */
        static uint32_t at;
        static int mask, root = -1;
        if (at != q_ms() / 20) {
            hs_chord hc;
            uint8_t hp[8];
            int hn, j;
            at = q_ms() / 20, mask = 0, root = -1;
            if (c_hs_chord(t, DV_MFX_SLOT(C.dev[t]), &hc, hp, &hn)) {
                for (j = 0; j < hc.n; j++)
                    mask |= 1 << hc.pc[j];
                root = hc.root;
            }
        }
        if (mask >> (pitch % 12) & 1)
            return pitch % 12 == root ? C_WHITE : m_track_col(t);
        return m_t_in_scale(k, pitch) ? C_DGREY : C_OFF;
    }
    if (k->type == TY_KIT) {
        if (col < 4 || m_kit_both(k))
            return pitch - 36 == k->pad_sel ? m_track_col(t) : m_track_dim(t);
        if (m_kit_lays(k)) {                            /* the chosen pad's layers: the lower two rows choose one, the upper two play the pad at eight pitches */
            const int i = (r & 1) * 4 + col - 4, has = i < m_lay_n(k, k->pad_sel & (FD_NPAD - 1));
            return r >= 2 ? m_track_dim(t) : !has ? C_OFF : i == k->lay_sel ? C_WHITE : m_track_col(t);
        }
        return (r * 4 + col - 4) >= 12 ? C_LGREY : C_GREY;
    }
    if (((pitch - m_t_root(k)) % 12 + 12) % 12 == 0)
        return m_track_col(t);
    if (k->layout == LY_KEYS)
        return (r & 1) ? C_DGREY : m_t_in_scale(k, pitch) ? C_LGREY : C_GREY;
    return m_t_in_scale(k, pitch) ? C_LGREY : C_DGREY;
}

/* A kit's pads in Note Mode, in exact colours (docs/M0-AUDIT.md 48; the rule is RemoteFM1 for Move's kit's): a pad that
 * holds a sound is its track's colour, dim; while it sounds, whatever struck it, bright; the chosen pad is white, and
 * flashes its track's colour as it sounds (the owner's: with no flash it could not be seen to play); a pad held is
 * white; a pad with no sound is dark. The right sixteen are the chosen pad at sixteen strengths: white,
 * brighter the harder. 0: the pads are something else now, and the palette lights them */
#define GLOW_MS 150u
static int g_glow_t = -1;
static uint8_t g_glow_n[FD_NPAD];
static uint32_t g_glow[FD_NPAD];
static void kit_glow(uint32_t now)
{
    const int t = C.trk;
    int l;
    if (P.t[t].type != TY_KIT) {
        g_glow_t = -1;
        return;
    }
    for (l = 0; l < FD_NPAD; l++) {
        const uint8_t n = (uint8_t)d_pad_hits(t, l);
        if (g_glow_t == t && n != g_glow_n[l])
            g_glow[l] = now ? now : 1;
        else if (g_glow_t != t)
            g_glow[l] = 0;
        g_glow_n[l] = n;
    }
    g_glow_t = t;
}
static int n_empty_pad(const fd_track *k, int p) { return m_lay_n(k, p) < 2 && m_pad_empty(&k->slot[p]); }
static int kit_pad_rgb(int pad, uint32_t now, int rgb[3])
{
    const int t = C.trk, r = pad / 8, col = pad % 8;
    const fd_track *k = &P.t[t];
    const uint8_t *c = m_track_rgb(t);
    int f = 0, white = 0, hs[16], idx[FD_CHORD], n, i, j;
    if ((C.ov && C.ov != OV_LAYOUT && !(C.ov == OV_LIB && C.lib_kit)) || C.sampling || C.grab || C.mode != MODE_NOTE || c_loop_mode() || k->type != TY_KIT)
        return 0;
    if (col < 4 || m_kit_both(k)) {                     /* a pad of the kit: the shown bank's on the left, or, with both shown, bank 2's on the right */
        const int l = c_pad_pitch(t, pad) - 36, empty = k->slot[l].src == SRC_SAMPLE && d_sample_frames(t, l) < 2;
        const int glow = g_glow[l] && now - g_glow[l] < GLOW_MS;
        if (C.padpitch[pad] >= 0)
            white = 255;
        else if (l == (k->pad_sel & (FD_NPAD - 1))) {              /* the chosen pad: white, and its track's colour for the moment it sounds */
            if (glow) f = 256;
            else white = 255;
        } else if (!empty)
            f = glow ? 256 : m_pad_heard(k, l) ? 80 : 20;      /* one that is muted, or soloed over: barely lit */
        if (c_held_steps(hs)) {                         /* a held step shows the pads on it in white */
            n = m_step_notes(c_clip(), hs[0], idx);
            for (i = 0; i < n; i++)
                if (c_clip()->n[idx[i]].pitch == 36 + l)
                    white = 255;
        }
    } else if (m_kit_lays(k)) {
        /* The chosen pad's layers (docs/M0-AUDIT.md 82). The lower two rows choose: a layer is its track's colour, the
         * chosen one white, a muted one barely lit, a place with no layer dark, but the first free one, which is barely
         * lit: a press makes a layer there. The upper two are the whole pad at eight pitches. */
        const int p = k->pad_sel & (FD_NPAD - 1), i = (r & 1) * 4 + col - 4, s = i < m_lay_n(k, p) ? m_lay_slot(k, p, i) : -1;
        const int full = s >= 0 && !m_pad_empty(&k->slot[s]), mute = s >= 0 && k->slot[s].lay[LA_MUTE] > 0.5f;
        static uint8_t seen[FD_NLAY];
        static uint32_t at[FD_NLAY];
        static int of = -1;
        if (s >= 0) {                                   /* a layer's strikes, counted by the engine: lit for a moment after each */
            const uint8_t hn = (uint8_t)d_lay_hits(t, s);
            if (of == t * FD_NPAD + p && hn != seen[i] && r < 2)
                at[i] = now ? now : 1;
            if (r < 2)
                seen[i] = hn;
        }
        if (r == 1 && col == 7)
            of = t * FD_NPAD + p;                       /* (the last of the pads that choose: every count has been read for this pad) */
        if (r >= 2)                                     /* the pad at eight pitches: its track's colour, brighter the higher; the pad's own pitch white; held, white */
            white = C.padlay[pad] ? 255 : i == 0 ? 70 : 0, f = 40 + i * 12;
        else if (s < 0)
            white = i == m_lay_n(k, p) && !(m_lay_n(k, p) < 2 && m_pad_empty(&k->slot[p])) ? 10 : 0;     /* the first free place: barely lit, a press makes a layer there */
        else if (i == k->lay_sel)
            white = 255;
        else
            f = !full ? 20 : mute ? 20 : at[i] && now - at[i] < GLOW_MS ? 256 : 110;
        if (r < 2 && s < 0 && !white) {
            rgb[0] = rgb[1] = rgb[2] = 0;
            return 1;
        }
        if (r >= 2 && n_empty_pad(k, p)) {
            rgb[0] = rgb[1] = rgb[2] = 0;
            return 1;
        }
    } else if (m_kit_pitch(k)) {                        /* the chosen pad at sixteen pitches: its track's colour, brighter the higher; its own pitch white, when it is among them; held, white */
        const int i = r * 4 + col - 4;
        if (n_empty_pad(k, k->pad_sel & (FD_NPAD - 1))) {
            rgb[0] = rgb[1] = rgb[2] = 0;
            return 1;
        }
        white = C.padlay[pad] ? 255 : i + C.pbase[t] == 0 ? 90 : 0, f = 30 + i * 9;
        if (c_held_steps(hs)) {                         /* a held step: the pitch the chosen pad has on it, white (docs/M0-AUDIT.md 92) */
            const int p = k->pad_sel & (FD_NPAD - 1);
            n = m_step_notes(c_clip(), hs[0], idx);
            for (white = 0, j = 0; j < n; j++)
                if (c_clip()->n[idx[j]].pitch == 36 + p && c_step_semis(t, c_clip(), hs[0], p) == i + C.pbase[t])
                    white = 255;
        }
    } else {
        const int i = r * 4 + col - 4;
        white = C.padpitch[pad] >= 0 ? 255 : 36 + i * 10;
        if (c_held_steps(hs)) {                         /* a held step: how hard the chosen pad is on it. The sixteen dim, that one white */
            n = m_step_notes(c_clip(), hs[0], idx);
            white = 0, f = 30 + i * 9;
            for (j = 0; j < n; j++)
                if (c_clip()->n[idx[j]].pitch == 36 + (k->pad_sel & (FD_NPAD - 1)) && ((c_clip()->n[idx[j]].vel + 1) / 8 - 1 < 0 ? 0 : (c_clip()->n[idx[j]].vel + 1) / 8 - 1 > 15 ? 15 : (c_clip()->n[idx[j]].vel + 1) / 8 - 1) == i)
                    white = 255;
        }
    }
    rgb[0] = white ? white : c[0] * f / 256, rgb[1] = white ? white : c[1] * f / 256, rgb[2] = white ? white : c[2] * f / 256;
    return 1;
}

/* The mixer on the pads (docs/mockups/move-screen 19): a column a track. LEVEL: its meter, green, lit from the bottom, the
 * top lit pad dimmer as the signal falls inside its quarter; while the track is touched, its level in its own colour.
 * The sends: their amounts, in the tracks' colours. PAN: where the track sits, full left at the bottom */
static void fad_led(int pad)
{
    static const uint8_t GREEN[3] = { 0, 255, 0 };
    static const uint8_t STRIP[3] = { 200, 200, 200 };   /* the second bank's strips: white, dim to bright (34 C) */
    const int t = pad % 8, r = pad / 8, meter = c_fad_pg() == SP_LEVEL && Q.playing && !c_fad_level(t);     /* stopped, the levels always (the owner, docs/M0-AUDIT.md 219) */
    int dv, id;
    const int has = c_mcol(t, c_fad_pg(), &dv, &id), bank = c_mixbank();
    const uint8_t *c = meter ? GREEN : bank ? STRIP : m_track_rgb(t);
    const float m = bank ? (t == 2 ? d_meter(FD_NT) : x_ret_meter(t)) : d_meter(t);
    float v = !has ? 0 : meter ? (bank ? !((P.rmute >> t & 1) && t < 2) : q_heard(t)) * sqrtf(m > 1 ? 1 : m) : dev_get(t, dv, id);
    if (!has) {                                         /* an empty column of the second bank: dark */
        led_rgb(0, N_PAD0 + pad, 0, 0, 0);
        return;
    }
    int f;                                              /* how bright, in eighths */
    if (c_fad_pg() == SP_PAN) {
        const float off = (v - 0.5f) * 2;
        f = fabsf(off) < 0.2499f ? (r == 1 || r == 2) : fabsf(off) < 0.7499f ? r == (off < 0 ? 1 : 2) : r == (off < 0 ? 0 : 3);
        f *= 8;
    } else {
        f = (int)ceilf((v * 4 - (float)r) * 8 - 0.02f);
        f = f < 0 ? 0 : f > 8 ? 8 : f;
    }
    led_rgb(0, N_PAD0 + pad, c[0] * f / 8, c[1] * f / 8, c[2] * f / 8);
}
/* S1 and S2 under a track's column, there and in Session Mode (19, 20). S1: blue, or dark red while the track is muted, or
 * yellow while it is soloed (muted and soloed, it is silent: dark red); the chosen track's goes from bright to dim, 1 s a
 * cycle. S2: red while the track is armed */
static void mix_led(int i, uint32_t now)
{
    static const uint8_t S1[3][3] = { { 0, 60, 255 }, { 120, 0, 0 }, { 255, 200, 0 } };
    const int t = i / 2, dim = t == C.trk && (now / 500u & 1u) ? 5 : 1;
    const uint8_t *c = S1[P.t[t].mute ? 1 : P.t[t].solo ? 2 : 0];
    if (c_mixbank() || c_ssview()) {                    /* the second bank, or Session Mode among the returns: a return's S1, blue or dark red while it is muted; the master's and every S2 dark (34 C; 289, 301) */
        const uint8_t *q = S1[(P.rmute >> t & 1) ? 1 : 0];
        if (!(i & 1) && t < 2) led_rgb(0, N_STEP0 + i, q[0], q[1], q[2]);
        else led_send(0, N_STEP0 + i, C_OFF);
        return;
    }
    if (i & 1) led_send(0, N_STEP0 + i, (uint8_t)(q_armed(t) ? C_RED : C_OFF));
    else led_rgb(0, N_STEP0 + i, c[0] / dim, c[1] / dim, c[2] / dim);
}
/* a shortcut that is a thing switched on, or a list or page standing open: its step is lit while Shift is held */
static int shift_on(int i)
{
    return c_shift_open(i) || (i == 5 && P.metro);
}
static uint8_t step_led(int i, int blink, int fast, int shift)
{
    const int t = C.trk;
    const fd_clip *c = c_clip();
    (void)fast;
    if (shift)                                          /* Shift held: the steps are the shortcuts, not the clip's steps (docs/M0-AUDIT.md 91) */
        return shift_on(i) ? C_WHITE : C_OFF;
    if (C.ov || C.sampling)
        return C_OFF;
    if (c_pgate(t) >= 0) {                              /* PULSE GATE's page: its PATTERN, an open step lit as a step with a note, a shut one dim; the step it is on green */
        const int sl = c_pgate(t), pat = (int)lroundf(P.t[t].insp[sl][6]) & 0xFFFF;
        if (C.step[i].down)
            return C.step[i].held ? m_track_col(t) : C_WHITE;
        if (Q.playing && x_gate_step(t, sl) == i)
            return C_GREEN;
        return pat >> i & 1 ? C_WHITE : m_track_dim(t);
    }
    if (c_mfx_front(t, MZ_CROOT)) {                     /* CHORALROOT's front: its chord keys, types blue, extensions amber, lit when down (2.4) */
        const int sl = DV_MFX_SLOT(C.dev[t]), k = P.t[t].mblob[sl][0];
        if (i >= 8)
            return C_OFF;
        return k >> i & 1 ? (i < 4 ? C_BLUE : C_AMBER) : (i < 4 ? C_DBLUE : C_DGREY);
    }
    if (c_mfx_front(t, MZ_GRIII)) {                     /* GRIII's front: the chosen voice's first sixteen steps, the one playing green (2.8) */
        const int sl = DV_MFX_SLOT(C.dev[t]), v = C.gr_voice & 3;
        uint8_t zv[FD_ZVIEW];
        uint32_t bits;
        z_view(t, sl, zv);
        memcpy(&bits, zv + 4 * v, 4);
        if (i >= zv[20 + v])
            return C_OFF;
        if (Q.playing && zv[16 + v] == i)
            return C_GREEN;
        return P.t[t].mblob[sl][8 * v + 7] ? (bits >> i & 1 ? C_GREY : C_DGREY) : bits >> i & 1 ? C_PINK : C_DGREY;
    }
    if (c_qt_rec(t))                                    /* QUARTET recording: REST, TIE, RATCHET on steps 14 to 16, dim yellow, bright while pressed (9.17) */
        return i < 13 ? C_OFF : C.arp_down >> i & 1 ? 40 : 77;
    if (c_ev_own(t) >= 0) {                             /* EVIL GENIUS's OWN: its steps lit to LENGTH, a step that moves brighter, the LOOP step amber (5.5) */
        const int16_t *o = P.t[t].sblob + c_ev_own(t) * EV_OWNN;
        if (C.arp_down >> i & 1)
            return C_WHITE;
        if (i >= ev_own_len(o))
            return C_OFF;
        if (i + 1 == ev_own_loop(o) && i > 0)
            return C_AMBER;
        return o[i] ? C_BLUE : C_DBLUE;
    }
    if (c_arp_front(t)) {                               /* an ARP's front: its sixteen steps, each by its kind (docs/DEVICES-PLAN.md 2.1) */
        const int sl = DV_MFX_SLOT(C.dev[t]), k = P.t[t].mblob[sl][i];
        uint8_t zv[FD_ZVIEW];
        z_view(t, sl, zv);
        if (C.arp_down >> i & 1)
            return C_WHITE;
        if (i >= (int)lroundf(P.t[t].mfxp[sl][11]))
            return C_OFF;
        if (zv[0] == i + 1)
            return C_GREEN;
        return k == 0 ? (P.t[t].mblob[sl][16 + i] ? C_BLUE : C_PINK) : k == 1 ? C_DGREY : k == 2 ? C_GREY : C_AMBER;
    }
    if (C.loop_latch || (C.loop.down && (C.loop.held || C.loop.used) && !Q.fill)) {     /* the steps are the pages (the lane owner's: a strip's too, 255) */
        const int e = m_clip_end(c), lo = c_lo();
        if (C.step[i].down)
            return C_WHITE;
        if (i >= c->pages)
            return C.ghost && i == C.spage[lo] ? (blink ? C_WHITE : C_DGREY) : C_OFF;
        if (i == q_page(lo) && blink)
            return C_GREEN;
        if (i == C.spage[lo])
            return C_WHITE;
        return i >= c->la && i <= e ? LC_COL : LC_DIM;
    }
    {                                                   /* the lane owner's steps: a track's, or a strip's in its own colour (LC_COL, LC_DIM: 260) */
        const int lo = c_lo(), s = C.spage[lo] * 16 + i, a = m_clip_start(c), in = s >= a && s < a + c->len;
        if (c_step_dead(lo, c, s))                      /* a step with no job is dark (R3) */
            return C_OFF;
        if (C.step[i].down)
            return C.step[i].held ? LC_COL : C_WHITE;
        if (s == q_step(lo))
            return C_GREEN;
        if (C.cb_clip == lo * FD_NC + c_lo_sel(lo) && ((C.cb_mark[s / 32] >> (s % 32)) & 1u) && blink)
            return C_OFF;
        if (c_step_on(lo, c, s))
            return in ? C_WHITE : C_LGREY;
        if (m_step_locks(c, s) || c->t[s].func)
            return LC_COL;
        if (C.spage[lo] >= c->pages)
            return C_DGREY;
        return in ? LC_EMPTY : C_DGREY;
    }
}


/* ------------------------------------------------------------------ the arranger on the Move (docs/mockups/arranger-move, M0-AUDIT 620):
 * as render/draw.py lights it. A pad: where an item starts, its row's colour (an item with a clip of its own, halfway to white: decided 10);
 * where it goes on, a third of it; a muted row a fifth; a row that plays its session light grey; chosen white. The pad under the playhead
 * comes and goes blue while its row follows the arrangement, dark green where nothing is. Blue is only ever the arrangement */
static const uint8_t SX_FULL[3][3] = { { 122, 165, 216 }, { 178, 156, 245 }, { 234, 230, 212 } };     /* the returns and the master at full */
/* an open lane as this frame's lights show it (674): what it holds under each column of pads, at the playhead, and which steps have a point in them, any of its
 * points (decided 24) */
static struct { float up[8], now; int has[8], has_now; uint16_t pts; } LN;
static void arr_lane_pass(void)
{
    const arr_lane_view *w = c_arr_lane_now();
    const int st = c_arr_step(), n = w->n;
    int i, k;
    for (i = k = 0; i < 8; i++) {                       /* (its points and the columns both in order of time: walked once) */
        const float p = (float)(C.arr_at + i * 2 * st) / 4.0f;
        while (k < n && (float)w->at[k] <= p) k++;      /* (k: the first after it) */
        LN.has[i] = k > 0 || (n && !w->l.jump);
        LN.up[i] = !LN.has[i] ? 0 : !k ? w->v[0] : k == n || w->l.jump ? w->v[k - 1]
                 : w->v[k - 1] + (w->v[k] - w->v[k - 1]) * (p - (float)w->at[k - 1]) / (float)(w->at[k] - w->at[k - 1]);
    }
    LN.now = c_arr_lane_at(&w->l, (float)Q.apos, &LN.has_now), LN.pts = 0;
    for (i = k = 0; i < 16; i++) {
        const int p0 = (C.arr_at + i * st) / 4, p1 = (C.arr_at + (i + 1) * st) / 4;
        while (k < n && w->at[k] < p0) k++;
        if (k < n && w->at[k] < (p1 > p0 ? p1 : p0 + 1)) LN.pts |= (uint16_t)(1u << i);
    }
    c_arr_lane_over();
}
static const uint8_t *arr_rgb(int row) { return row < FD_NT ? m_track_rgb(row) : SX_FULL[(row - FD_NT) % 3]; }
static void arr_pad_led(int i, int blink)
{
    const int r = 3 - i / 8, col = i % 8, row = C.arr_row + r, st = c_arr_step();
    const int a = C.arr_at + col * 2 * st, b = a + 2 * st, ph = Q.apos * 4;
    static arr_vi rows[4][FD_NARR * 2];                 /* (the four rows, worked out once a pass over the pads: 657) */
    static int rown[4];
    const arr_vi *v = rows[r];
    const uint8_t *c;
    int k, n, hit = -1, head = 0, away, ga, gn, bl;
    if (!i)
        for (k = 0; k < 4; k++)
            rown[k] = C.arr_row + k <= FD_NT + 2 && !c_arr_laning() ? c_arr_items(C.arr_row + k, rows[k], FD_NARR * 2) : 0;
    if (C.arr_pdown >> i & 1 && !(C.ah_on == 1 && C.ah_held)) {      /* a press shows as a press */
        led_send(0, N_PAD0 + i, C_WHITE);
        return;
    }
    if (c_arr_laning()) {                               /* a lane open: a column lit up to the height it holds there, the top one bright (623) */
        int up = (int)ceilf(LN.up[col] * 4.0f - 0.001f) - 1;     /* (a quarter's own top is its row's, so a pad pressed as hard as can be lights the row it is in: 672) */
        up = up > 3 ? 3 : up < 0 ? 0 : up, c = arr_rgb(c_arr_row());
        if (!LN.has[col] || i / 8 > up) led_send(0, N_PAD0 + i, C_OFF);
        else if (i / 8 == up) led_rgb(0, N_PAD0 + i, c[0], c[1], c[2]);
        else led_rgb(0, N_PAD0 + i, c[0] * 34 / 100, c[1] * 34 / 100, c[2] * 34 / 100);
        return;
    }
    if (row > FD_NT + 2) {
        led_send(0, N_PAD0 + i, C_OFF);
        return;
    }
    n = rown[r], c = arr_rgb(row), away = c_arr_away(row);
    for (k = 0; k < n; k++) {
        const int i0 = v[k].at * 4, i1 = (v[k].at + v[k].len) * 4;
        if (v[k].flags & VI_GHOST)
            continue;
        if ((v[k].flags & VI_REC) && i0 < b && a < i1) {     /* being recorded: red (624) */
            led_send(0, N_PAD0 + i, C_RED);
            return;
        }
        if (a <= i0 && i0 < b) {
            hit = k, head = 1;
            break;
        }
        if (i0 < a && a < i1)
            hit = k;
    }
    if (C.ah_on == 2 && C.ah_held && row == C.ah_row && hit < 0 && a / 4 >= C.ah_at) {     /* laying: the held pad white, the empty pads after it it can fill to grey */
        int k2, free = 1;
        for (k2 = 0; k2 < n; k2++)
            if (!(v[k2].flags & VI_GHOST) && v[k2].at >= C.ah_at && v[k2].at * 4 < a)
                free = 0;
        if (a / 4 == C.ah_at) { led_send(0, N_PAD0 + i, C_WHITE); return; }
        if (free) { led_send(0, N_PAD0 + i, C_GREY); return; }
    }
    if (c_arr_cutting(&ga, &gn) && ga * 4 < b && a < (ga + gn) * 4) {      /* bars that would be cut out: red, dark red where nothing is (803) */
        led_send(0, N_PAD0 + i, hit >= 0 ? C_RED : C_DRED);
        return;
    }
    if (C.rn_on == 1 && row == C.rn_row && (int)P.loop_a * 4 < b && a < (int)(P.loop_a + P.loop_n) * 4) {      /* RENDER: where its clip will be (805) */
        led_send(0, N_PAD0 + i, C_DRED);
        return;
    }
    bl = hit >= 0 ? c_arr_blink(row, v[hit].at) : -1;
    if (bl >= 0) {                                      /* what was just done: it blinks, white and its colour, as on the screen (802) */
        if (bl) led_send(0, N_PAD0 + i, C_WHITE);
        else if (head) led_rgb(0, N_PAD0 + i, c[0], c[1], c[2]);
        else led_rgb(0, N_PAD0 + i, c[0] * 34 / 100, c[1] * 34 / 100, c[2] * 34 / 100);
        return;
    }
    if (hit >= 0 && c_arr_copied(v[hit].row0, v[hit].at)) {        /* copied: it blinks white */
        if (blink) led_send(0, N_PAD0 + i, C_WHITE);
        else led_rgb(0, N_PAD0 + i, c[0], c[1], c[2]);
        return;
    }
    if (hit >= 0 && (v[hit].flags & (VI_SEL | VI_HELD))) {        /* chosen, or in the hand: white */
        led_send(0, N_PAD0 + i, C_WHITE);
        return;
    }
    if (Q.playing && a <= ph && ph < b) {               /* the playhead's pad */
        if (hit < 0) { led_send(0, N_PAD0 + i, C_DGREEN); return; }
        if (!away) {
            if (blink) led_send(0, N_PAD0 + i, C_BLUE);
            else led_rgb(0, N_PAD0 + i, c[0], c[1], c[2]);
            return;
        }
    }
    if (hit < 0) {
        const arr_mk *g;
        int dots = c_arr_gap(&ga, &gn) && ga * 4 < b && a < (ga + gn) * 4;     /* bars that would go in, or what is gone and still in dots on the screen: grey (802, 803) */
        for (k = c_arr_gone(row, &g); k-- > 0 && !dots;)
            dots = g[k].at * 4 < b && a < (g[k].at + g[k].len) * 4;
        led_send(0, N_PAD0 + i, dots ? C_GREY : C_OFF);
        return;
    }
    if (away) {                                         /* it plays its session: grey, no blue */
        led_send(0, N_PAD0 + i, head && !c_arr_muted(row) ? C_LGREY : C_DGREY);
        return;
    }
    if (c_arr_muted(row))
        led_rgb(0, N_PAD0 + i, c[0] / 5, c[1] / 5, c[2] / 5);
    else if (!head)
        led_rgb(0, N_PAD0 + i, c[0] * 34 / 100, c[1] * 34 / 100, c[2] * 34 / 100);
    else if (v[hit].flags & VI_OWN)                     /* its own clip: its colour halfway to white, never as white as chosen */
        led_rgb(0, N_PAD0 + i, c[0] * 55 / 100 + 115, c[1] * 55 / 100 + 115, c[2] * 55 / 100 + 115);
    else
        led_rgb(0, N_PAD0 + i, c[0], c[1], c[2]);
}
/* a step: the ruler. Every fourth grey to count by, the loop light grey with its ends white, the playhead green. Loop held: a step a
 * screenful of the song, the one shown white, the playhead's green, the song's grey, one past it dim */
static void arr_step_led(int i)
{
    const int st = c_arr_step(), sp = 16 * st, ph = Q.apos * 4;
    int v, ga, gn;
    if (C.step[i].down)
        v = C_WHITE;
    else if (c_arr_holding())                           /* an item held: the steps inside it amber, the places it can be cut; the rest dark */
        v = c_arr_cut_step(i) ? C_AMBER : C_OFF;
    else if (c_arr_pages()) {
        const int a = i * sp, end = c_arr_songlen() * 4;
        v = a <= ph && ph < a + sp ? C_GREEN : a == C.arr_at / sp * sp ? C_WHITE : a < end ? C_GREY : a < end + sp ? C_DGREY : C_OFF;
    } else {
        const int a = C.arr_at + i * st, on = c_arr_loop(&ga, &gn), l0 = ga * 4, l1 = (ga + gn) * 4;
        v = i % 4 == 0 ? C_GREY : C_DGREY;
        if (on && l0 <= a && a < l1)
            v = a == l0 || a + st >= l1 ? C_WHITE : C_LGREY;
        if (a <= ph && ph < a + st)
            v = C_GREEN;
        if (c_arr_gap(&ga, &gn) && a < (ga + gn) * 4 && a + st > ga * 4)      /* bars that would go in: white; be cut out: red (803) */
            v = C_WHITE;
        if (c_arr_cutting(&ga, &gn) && a < (ga + gn) * 4 && a + st > ga * 4)
            v = C_RED;
        if (C.copy.down && C.copy.held && (C.acb || C.ccb_has) && !C.in_on && !c_arr_laning()) {      /* Copy held, something copied: a step takes the paste (804) */
            if (a % 256) led_rgb(0, N_STEP0 + i, 89, 89, 89);
            else led_send(0, N_STEP0 + i, C_LGREY);
            return;
        }
        {
            int jp;
            if (q_arr_jump_wait(&jp) && jp >= 0 && a <= jp * 4 && jp * 4 < a + st && (C.now / 125u) & 1u)     /* a jump waiting for the launch quantize: its step blinks (decided 12) */
                v = C_WHITE;
        }
        if (c_arr_laning()) {                           /* a lane's points in the row's colour; a ramp's ends white, the steps between dim (623) */
            const uint8_t *c = arr_rgb(c_arr_row());
            const int p0 = a / 4, p1 = (a + st) / 4 > p0 ? (a + st) / 4 : p0 + 1;
            if (C.rp_on && p1 > C.rp_a && p0 <= C.rp_d) {
                if (p0 <= C.rp_a || p1 > C.rp_d) led_send(0, N_STEP0 + i, C_WHITE);
                else led_rgb(0, N_STEP0 + i, c[0] * 34 / 100, c[1] * 34 / 100, c[2] * 34 / 100);
                return;
            }
            if (LN.pts >> i & 1 && v != C_GREEN) {
                led_rgb(0, N_STEP0 + i, c[0], c[1], c[2]);
                return;
            }
        }
    }
    led_send(0, N_STEP0 + i, v);
}
static void arr_track_led(int i, int blink)             /* a track button: its row's name, as in Note Mode */
{
    const int row = C.arr_row + i;
    const uint8_t *c;
    if (row > FD_NT + 2) { led_send(1, CC_TRACK1 - i, C_OFF); return; }
    c = arr_rgb(row);
    if (C.trkb[i].down) { led_send(1, CC_TRACK1 - i, C_WHITE); return; }
    if (row < FD_NT && P.t[row].solo) { led_send(1, CC_TRACK1 - i, C_BLUE); return; }      /* (a soloed track's stays blue: rule 3) */
    if (c_arr_away(row)) {                              /* it plays its session: comes and goes */
        if (row == c_arr_row()) led_send(1, CC_TRACK1 - i, blink ? C_WHITE : C_GREY);
        else if (blink) led_send(1, CC_TRACK1 - i, C_GREY);
        else led_rgb(1, CC_TRACK1 - i, c[0], c[1], c[2]);
        return;
    }
    if (row == c_arr_row()) led_send(1, CC_TRACK1 - i, C_WHITE);
    else if (c_arr_muted(row)) led_rgb(1, CC_TRACK1 - i, c[0] * 3 / 10, c[1] * 3 / 10, c[2] * 3 / 10);
    else led_rgb(1, CC_TRACK1 - i, c[0], c[1], c[2]);
}
static void arr_knob_led(int i)                         /* knobs 5 to 8 always lit, as bright as their values; 1 to 4 the chosen item's */
{
    static const uint8_t LV[4] = { C_DGREY, C_GREY, C_LGREY, C_WHITE };
    const float sl = (float)c_arr_songlen();
    float v = -1;
    int k;
    if (c_arr_laning()) {                               /* a lane takes all eight: knob 1 its value, knob 2 a ramp's BEND (623; R3) */
        if (i == 0) v = LN.has_now ? LN.now : 0;
        else if (i == 1 && C.rp_on) v = (float)(C.rp_bend + 100) / 200.0f;
    } else if (i < 4 && C.arr_nsel == 1) v = (float)(4 - i) / 4.0f;     /* the chosen item's: lit (622) */
    else if (i == 4) v = P.loop_n ? (float)P.loop_a / sl : 0;
    else if (i == 5) v = P.loop_n ? (float)P.loop_n / sl : 0;
    else if (i == 6) v = (P.bpm - 40) / 200;
    else if (i == 7) v = (float)C.arr_zoom / (AZ_N - 1);
    if (v < 0) { led_send(1, CC_KNOB1 + i, C_OFF); return; }
    k = (int)(v * 4);
    led_send(1, CC_KNOB1 + i, LV[k < 0 ? 0 : k > 3 ? 3 : k]);
}
void leds_update(uint32_t now)
{
    const int blink = (int)((now / 250u) & 1u), fast = (int)((now / 90u) & 1u), t = C.trk;
    const int shift = c_shift() && !(C.toggle.down && !C.toggle.held && !C.toggle.used);
    fd_target g;
    int i;
    kit_glow(now);
    if (c_arr_laning())
        arr_lane_pass();
    for (i = 0; i < 32; i++) {
        int rgb[3];
        if (C.ov == OV_NAME) {                          /* a name being written: a pad that types is lit, the space blue, the rest dark (docs/M0-AUDIT.md 98) */
            const char ch = c_name_key(i, C.shift.down || C.shift_latch);
            led_send(0, N_PAD0 + i, (uint8_t)(!ch ? C_OFF : ch == ' ' ? C_BLUE : C_WHITE));
            continue;
        }
        if ((C.ov == OV_PMENU && C.ov_sel == 8) || (C.ov == OV_PROJ && C.ov_col)) {       /* a project's colour, on every pad: its own while it is chosen, the one's under the wheel in the projects' list */
            const uint8_t *q = FD_PROJ_RGB[(C.ov == OV_PMENU ? P.col : C.ov_col) & 15];
            led_rgb(0, N_PAD0 + i, q[0] / 2, q[1] / 2, q[2] / 2);
            continue;
        }
        if (c_trow_colour(C.ov_sel)) {                  /* a track's, while its row is chosen: as the project's (549) */
            const uint8_t *q = m_track_rgb(C.trk);
            led_rgb(0, N_PAD0 + i, q[0] / 2, q[1] / 2, q[2] / 2);
            continue;
        }
        if (C.ov == OV_PAGES) {
            pages_led(i);
            continue;
        }
        if (c_arr() && (!C.ov || arri_song_list())) {     /* the arranger: the map (620), and under the song's list: ADD BARS and CUT BARS show what they would do (803) */
            arr_pad_led(i, blink);
            continue;
        }
        if (c_sview() && !C.ov) {                       /* the returns and the master: the pads dark; in loop mode, the track's Loop pads on the strip's clip (255) */
            if (c_loop_mode()) lo_send(N_PAD0 + i, pad_led(i, blink));
            else led_rgb(0, N_PAD0 + i, 0, 0, 0);
            continue;
        }
        if (c_ssview() && !C.ov) {                      /* Session Mode among the returns: the first three columns their clips (34 E) */
            const int col = i % 8, scn = C.scene_top + 3 - i / 8;
            if (col > 2 || scn >= FD_NC) led_send(0, N_PAD0 + i, C_OFF);
            else {
                const int has = !m_clip_empty(&P.sclip[col][scn]), pl = Q.playing && Q.sx[col].clip == scn;
                const int fol = P.afol >> (FD_NT + col) & 1;     /* (by its arranger: blue, as a track's; and with the clock stopped its session's clip white, as a track's: 566) */
                const int cp = C.ccb_has && C.ccb_t == FD_NT + col && C.ccb_c == scn && (C.copy.down || C.ccb_wait);     /* the copied clip while Copy is held or its paste waits (538); one about to stop: as a track's (275) */
                led_send(0, N_PAD0 + i, (uint8_t)(cp ? (blink ? C_WHITE : C_LGREY) : Q.playing && Q.sx[col].queued == scn ? (blink ? C_GREEN : C_DGREEN)
                                        : pl && Q.sx[col].queued != -1 ? (blink ? C_LGREY : C_DGREY) : pl && has && fol ? (blink ? C_BLUE : C_LGREY) : pl ? (blink ? C_WHITE : C_LGREY) : has && !fol && Q.sx[col].clip == scn ? C_WHITE : has ? C_LGREY
                                        : col == C.strk && scn == P.ssel[col] ? C_DGREY : C_OFF));
            }
            continue;
        }
        if (c_fad()) {
            fad_led(i);
            continue;
        }
        if (c_stut(C.trk) >= 0) {                       /* STUTTER's page: every pad holds it; its track's colour, dim, bright while it repeats, a pad held white */
            const int on = P.t[C.trk].insp[c_stut(C.trk)][0] > 0.5f;
            led_send(0, N_PAD0 + i, c_stut_held(i) ? C_WHITE : on ? m_track_col(C.trk) : m_track_dim(C.trk));
            continue;
        }
        if (c_nb_pad(i, rgb) || kit_pad_rgb(i, now, rgb) || tank_rgb(i, rgb) || radio_rgb(i, rgb) || c_bend_rgb(i, rgb)) led_rgb(0, N_PAD0 + i, rgb[0], rgb[1], rgb[2]);     /* (BEND's first: 809) */
        else {
            const int v = pad_led(i, blink);
            if (c_nb_dim(v, rgb)) led_rgb(0, N_PAD0 + i, rgb[0], rgb[1], rgb[2]);
            else lo_send(N_PAD0 + i, v);
        }
    }
    for (i = 0; i < 16; i++) {
        if (c_arr() && !shift && (!C.ov || arri_song_list())) arr_step_led(i);     /* the arranger: the ruler (620) */
        else if (c_mix_steps() && !shift && !C.ov && !C.sampling) mix_led(i, now);     /* (a strip's steps: the track's step_led on the lane owner, 260) */
        else lo_send(N_STEP0 + i, step_led(i, blink, fast, shift));
        /* the icon under a step: lit when the step is a function (R6) */
        led_send(1, CC_STEP_ICON0 + i, (uint8_t)((shift && c_shift_live(i)) || c_shift_open(i) ? 124 : 0));       /* .. and while what it opened is open */
    }
    for (i = 0; i < 8; i++) {                           /* a knob in use is lit (R4), as bright as its value */
        static const uint8_t LV[4] = { C_DGREY, C_GREY, C_LGREY, C_WHITE };
        /* in a list or on a page a shortcut opened the knobs are not the device's: lit blue, not white (docs/M0-AUDIT.md 91) */
        static const uint8_t MB[4] = { 40, 96, 170, 255 };
        const int menu = (C.ov && !c_pl_pinned()) || C.tset || C.pads_view || C.mixer || C.mapv;
        float v;
        int k;
        if (C.ov && !c_pl_pinned()) {                   /* a list: knob 1 is the chosen row's value, where it has one */
            if (C.ov == OV_NAME && (i == 0 || i == 7)) {     /* a name: knob 1 its letter, knob 8 names made up */
                led_rgb(1, CC_KNOB1 + i, MB[2] / 6, MB[2] / 2, MB[2]);
            } else if (C.ov == OV_LAYOUT && c_target(i, &g)) {      /* the pad layouts: PAD BEND and BEND RANGE (793) */
                k = c_idle(&g, 0) ? 0 : (int)(par_norm(g.p, c_target_get(&g)) * 4);
                k = MB[k < 0 ? 0 : k > 3 ? 3 : k];
                led_rgb(1, CC_KNOB1 + i, k / 6, k / 2, k);
            } else if (i == 0 && c_ov_knob(&v)) {
                k = (int)(v * 4);
                k = MB[k < 0 ? 0 : k > 3 ? 3 : k];
                led_rgb(1, CC_KNOB1 + i, k / 6, k / 2, k);
            } else
                led_send(1, CC_KNOB1 + i, C_OFF);
            continue;
        }
        if (c_arr()) {                                  /* the arranger's knobs (620) */
            arr_knob_led(i);
            continue;
        }
        if (c_nb()) {                                   /* BEND: in the track's colour (809) */
            int rgb[3];
            c_nb_knob(i, rgb);
            led_rgb(1, CC_KNOB1 + i, rgb[0], rgb[1], rgb[2]);
            continue;
        }
        if (!c_target(i, &g)) {
            led_send(1, CC_KNOB1 + i, C_OFF);
            continue;
        }
        if (c_map_here() && (c_sx_strip() >= 0 || C.indev[t])) {     /* the mapping view: a knob is as bright as its value follows the source; one that cannot is dark (a return's: its own, never the hidden track's C.indev, BETA-18-REVIEW B5, C6, 293) */
            float amt;
            if (!c_map_amount(i, &amt)) {
                led_send(1, CC_KNOB1 + i, C_OFF);
                continue;
            }
            k = MB[(int)((amt < 0 ? -amt : amt) * 3.99f) & 3];
            led_rgb(1, CC_KNOB1 + i, k / 6, k / 2, k);
            continue;
        }
        if (c_idle(&g, 0)) {                            /* a knob that does nothing as things stand: lit, at its dimmest */
            if (menu) led_rgb(1, CC_KNOB1 + i, MB[0] / 6, MB[0] / 2, MB[0]);
            else led_send(1, CC_KNOB1 + i, LV[0]);
            continue;
        }
        if (!menu && g.dv == DV_SOUND && !g.trig && ((c_brackish(g.track) && g.p->id == BK_ONHIT) || (c_radio(g.track) && g.p->id == RX_ONHIT))) {     /* BRACKISH's ON HIT, and BAD RECEPTION's: dark, or the colour of what it does: NUDGE, DICE, UNDO (760) */
            static const uint8_t HIT[4][3] = { { 0, 0, 0 }, { 242, 210, 46 }, { 240, 122, 40 }, { 42, 127, 255 } };
            const uint8_t *q = HIT[(int)lroundf(c_target_get(&g)) & 3];
            led_rgb(1, CC_KNOB1 + i, q[0], q[1], q[2]);
            continue;
        }
        v = par_norm(g.p, c_target_get(&g));
        if (!c_held_steps(0) && !C.touch[i])             /* as it is heard: modulation pulses it, on any device (review B5) */
            v = par_norm(g.p, c_target_live(&g));
        if (g.p->curve == CV_BI || g.p->unit == U_PAN)  /* from the middle: dimmest there, brighter either way */
            v = fabsf(v - 0.5f) * 2;
        k = (int)(v * 4);
        k = k < 0 ? 0 : k > 3 ? 3 : k;
        if (menu) led_rgb(1, CC_KNOB1 + i, MB[k] / 6, MB[k] / 2, MB[k]);
        else led_send(1, CC_KNOB1 + i, LV[k]);
    }
    for (i = 0; i < 4; i++) {
        uint8_t v;
        if (c_arr()) {                                  /* the arranger: the rows (620) */
            arr_track_led(i, blink);
            continue;
        }
        if (c_sview()) {                                /* the returns and the master on the first three, the fourth dark (34 D) */
            v = i == 3 ? C_OFF : i == C.strk ? C_WHITE : C_GREY;
        } else if (C.mode == MODE_SESSION) {
            const int sc = C.scene_top + i;
            v = c_scene_playing(sc) ? C_GREEN : c_scene_has(sc) ? C_GREY : C_OFF;     /* (every lane owner's: V3, 331) */
        } else {
            const int bank = shift ? !C.bank : C.bank, tt = bank * 4 + i;     /* Shift held: the other bank's colours */
            if (C.trkb[i].down && !shift) v = C_WHITE;
            else if (P.t[tt].solo) v = C_BLUE;
            else if (tt == t) v = C_WHITE;
            else if (t % 4 == i && !shift) v = C_LGREY;                       /* selected, in the other bank */
            else v = P.t[tt].mute ? m_track_dim(tt) : m_track_col(tt);
        }
        led_send(1, CC_TRACK1 - i, v);
    }
    led_send(1, CC_SHIFT, white(C.shift.down || C.shift_latch));
    led_send(1, CC_MODE, (uint8_t)(c_mixbank() ? C_WHITE : c_sview() ? white((now / 600u) & 1u) : white(C.mode == MODE_SESSION || C.toggle.down)));     /* bright in a mixer's second bank; blinking slowly among the returns (34 C, D) */     /* bright in a mixer's second bank (34 C) */
    led_send(1, CC_BACK, (uint8_t)(C.ov || c_arr() || C.grab || C.mapv || C.mixer || C.trig_view || C.pads_view || C.tset || C.loop_latch || (C.mode == MODE_NOTE && C.indev[t]) ? 64 : 6));
    /* Capture and Sample are never dark where they do something (the owner, docs/M0-AUDIT.md 219): dim at rest. Capture does
     * nothing while another list is open; Sample, Sampling Mode, only on an audio track or a kit, and with Shift, Grab, on a sampler too */
    led_send(1, CC_CAPTURE, (uint8_t)(C.ov == OV_NAME || C.ov == OV_PAGES || (!C.ov && q_capture_n(t)) ? C_WHITE : !C.ov ? C_DGREY : 0));     /* .. and while it holds notes played and not recorded (docs/M0-AUDIT.md 99) */
    /* Sampling: lit while its mode is up, red while a recording runs; dim on an audio track, where it has a job (R4) */
    led_send(1, CC_SAMPLE, (uint8_t)(c_rec_busy() ? C_RED : C.sampling || C.grab ? C_WHITE
                                     : P.t[t].type == TY_AUDIO || P.t[t].type == TY_KIT || (P.t[t].type == TY_SAMPLER && c_shift()) ? C_DGREY : C_OFF));
    led_send(1, CC_MUTE, white(C.mute.down || P.t[t].mute));
    led_send(1, CC_COPY, white(C.copy.down || (C.cb_armed && blink)));
    led_send(1, CC_DELETE, white(C.del.down || C.ov == OV_NAME));
    led_send(1, CC_UNDO, 16);
    led_send(1, CC_LOOP, (uint8_t)(c_arr() ? white(P.loop_n != 0) : C.mode != MODE_NOTE ? white(C.stopm) : Q.fill ? (fast ? 124 : 16) : C.loop_latch ? 124 : C.loop.down ? 64 : 16));
    {
        const int kit = P.t[t].type == TY_KIT && C.mode == MODE_NOTE && !c_held_steps(0), b2 = (P.t[t].pad_sel & 16) != 0;
        const int banks = kit && !c_loop_mode() && !C.sampling && !C.ov;       /* a kit's two banks: lit toward the one there is to go to */
        led_send(1, CC_PLUS, (uint8_t)(c_arr() ? (C.arr_row > 0 ? 16 : 0) : kit ? (banks && !b2 ? 16 : 0) : 16));     /* (the arranger: toward the bank there is: 620) */
        led_send(1, CC_MINUS, (uint8_t)(c_arr() ? (C.arr_row < FD_NT ? 16 : 0) : kit ? (banks && b2 ? 16 : 0) : 16));
    }
    if (C.ov == OV_NAME) {
        led_send(1, CC_LEFT, (uint8_t)(C.nm_ok ? 16 : 0)), led_send(1, CC_RIGHT, (uint8_t)(C.nm_ok ? 0 : 16));
        led_send(1, CC_PLAY, (uint8_t)(Q.playing ? C_GREEN : C_GREY));
        led_send(1, CC_REC, (uint8_t)(Q.rec ? C_RED : C_DRED));
        return;
    }
    if (c_arr()) {                                      /* the arranger: back toward the song's start, on always (620) */
        led_send(1, CC_LEFT, (uint8_t)(C.arr_at > 0 ? 16 : 0));
        led_send(1, CC_RIGHT, 16);
        led_send(1, CC_PLAY, (uint8_t)(Q.playing ? C_GREEN : C_GREY));
        led_send(1, CC_REC, (uint8_t)((Q.rec || Q.arec || (c_rec_busy() && rc_get()->c < 0)) ? C_RED : C_DRED));
        return;
    }
    led_send(1, CC_LEFT, (uint8_t)(C.mode == MODE_SESSION ? (t > 0 ? 16 : 0) : C.spage[t] > 0 ? 16 : 0));
    led_send(1, CC_RIGHT, (uint8_t)(C.mode == MODE_SESSION ? (t < FD_NT - 1 ? 16 : 0) : C.spage[t] < FD_NPAGE - 1 ? 16 : 0));
    led_send(1, CC_PLAY, (uint8_t)(Q.playing ? C_GREEN : C_GREY));
    led_send(1, CC_REC, (uint8_t)(Q.rec || Q.arec ? C_RED : C_DRED));
}
