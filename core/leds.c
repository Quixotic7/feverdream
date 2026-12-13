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
        return v[1 + s] < 0 ? C_DGREY : FD_TRACK_COL[t];
    }
    {
        const int ch = c_strum_pad(t, pad), now = (int)lroundf(k->synth[ST_CHORD]);
        if (ch == SPAD_OPEN)
            return now == 0 ? C_WHITE : C_GREEN;
        if (ch == SPAD_UP || ch == SPAD_DOWN)
            return k->synth[ST_CAPO] > 0.5f ? C_LGREY : C_GREY;
        if (ch == now)
            return C_WHITE;
        return r == 1 ? FD_TRACK_COL[t] : r == 2 ? C_BLUE : C_AMBER;
    }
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
        if (C.ccb_has && C.ccb_t == tt && C.ccb_c == sc && C.copy.down)
            return blink ? C_WHITE : FD_TRACK_COL[tt];
        if (Q.playing && p->queued == sc)
            return blink ? C_GREEN : C_DGREEN;                          /* queued: pulsing green */
        if (Q.playing && p->clip == sc && p->queued != -1)
            return blink ? FD_TRACK_COL[tt] : FD_TRACK_DIM[tt];         /* about to stop */
        if (p->clip == sc && used)
            return Q.playing ? (blink ? C_WHITE : FD_TRACK_COL[tt]) : C_WHITE;
        if (used)
            return FD_TRACK_COL[tt];
        return P.t[tt].clip_sel == sc && tt == t ? C_DGREY : C_OFF;
    }
    if (c_loop_mode() && c_laning(t)) {                 /* a kit under LANES: the pads are the lane's own length, speed and direction (docs/M0-AUDIT.md 92) */
        const fd_lane *ln = &c->lane[k->pad_sel & (FD_NLANE - 1)];
        const int len = m_lane_len(c, k->pad_sel & (FD_NLANE - 1)), sp = ln->speed ? ln->speed - 1 : c->speed, dir = ln->dir ? ln->dir - 1 : c->dir;
        if (r <= 1) {
            const int kk = C.spage[t] * 16 + (1 - r) * 8 + col + 1, has = c_step_on(t, c, kk - 1);
            /* a pad a step of the page shown: bright where the step holds a note, so the length is set against
             * what is written (the owner, docs/M0-AUDIT.md 96); the lane's last step white; past it grey */
            return kk == len ? C_WHITE : kk < len ? (has ? FD_TRACK_COL[t] : FD_TRACK_DIM[t]) : has ? C_LGREY : C_DGREY;
        }
        if (r == 2)
            return col == sp ? C_WHITE : C_BLUE;
        if (col < DIR_N)
            return col == dir ? C_WHITE : C_AMBER;
        if (col == 4 || col == 5)                       /* whom they set: one lane, or all */
            return (col == 5) == (C.lane_all != 0) ? C_WHITE : C_DGREY;
        return col == 6 + c->feel ? C_WHITE : C_BLUE;
    }
    if (c_loop_mode()) {
        if (r <= 1) {
            const int kk = (1 - r) * 8 + col + 1, ll = m_clip_lastlen(c);
            if (c->feel && (kk - 1) % 4 == 3)
                return C_OFF;
            {
                const int has = c_step_on(t, c, m_clip_end(c) * 16 + kk - 1);      /* (the last page's steps: bright where one holds a note) */
                return kk == ll ? C_WHITE : kk < ll ? (has ? FD_TRACK_COL[t] : FD_TRACK_DIM[t]) : has ? C_LGREY : C_DGREY;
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
            return pitch % 12 == root ? C_WHITE : FD_TRACK_COL[t];
        return m_t_in_scale(k, pitch) ? C_DGREY : C_OFF;
    }
    if (k->type == TY_KIT) {
        if (col < 4 || m_kit_both(k))
            return pitch - 36 == k->pad_sel ? FD_TRACK_COL[t] : FD_TRACK_DIM[t];
        if (m_kit_lays(k)) {                            /* the chosen pad's layers: the lower two rows choose one, the upper two play the pad at eight pitches */
            const int i = (r & 1) * 4 + col - 4, has = i < m_lay_n(k, k->pad_sel & (FD_NPAD - 1));
            return r >= 2 ? FD_TRACK_DIM[t] : !has ? C_OFF : i == k->lay_sel ? C_WHITE : FD_TRACK_COL[t];
        }
        return (r * 4 + col - 4) >= 12 ? C_LGREY : C_GREY;
    }
    if (((pitch - m_t_root(k)) % 12 + 12) % 12 == 0)
        return FD_TRACK_COL[t];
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
    const uint8_t *c = FD_TRACK_RGB[t];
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
    if (C.mode == MODE_SESSION) {
        const int tt = i / 2;
        if (i & 1)
            return Q.tr[tt].clip >= 0 && c_clip_has(tt, Q.tr[tt].clip) ? C_GREY : C_OFF;
        if (C.step[i].down)
            return C_WHITE;
        return P.t[tt].solo ? C_BLUE : tt == t ? C_WHITE : P.t[tt].mute ? FD_TRACK_DIM[tt] : FD_TRACK_COL[tt];
    }
    if (c_pgate(t) >= 0) {                              /* PULSE GATE's page: its PATTERN, an open step lit as a step with a note, a shut one dim; the step it is on green */
        const int sl = c_pgate(t), pat = (int)lroundf(P.t[t].insp[sl][6]) & 0xFFFF;
        if (C.step[i].down)
            return C.step[i].held ? FD_TRACK_COL[t] : C_WHITE;
        if (Q.playing && x_gate_step(t, sl) == i)
            return C_GREEN;
        return pat >> i & 1 ? C_WHITE : FD_TRACK_DIM[t];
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
    if (C.loop_latch || (C.loop.down && (C.loop.held || C.loop.used) && !Q.fill)) {     /* the steps are the pages */
        const int e = m_clip_end(c);
        if (C.step[i].down)
            return C_WHITE;
        if (i >= c->pages)
            return C.ghost && i == C.spage[t] ? (blink ? C_WHITE : C_DGREY) : C_OFF;
        if (i == q_page(t) && blink)
            return C_GREEN;
        if (i == C.spage[t])
            return C_WHITE;
        return i >= c->la && i <= e ? FD_TRACK_COL[t] : FD_TRACK_DIM[t];
    }
    {
        const int s = C.spage[t] * 16 + i, a = c->la * 16, in = s >= a && s < a + c->len;
        if (c_step_dead(t, c, s))                       /* a step with no job is dark (R3) */
            return C_OFF;
        if (C.step[i].down)
            return C.step[i].held ? FD_TRACK_COL[t] : C_WHITE;
        if (s == q_step(t))
            return C_GREEN;
        if (C.cb_clip == t * FD_NC + P.t[t].clip_sel && ((C.cb_mark[s / 32] >> (s % 32)) & 1u) && blink)
            return C_OFF;
        if (c_step_on(t, c, s))
            return in ? C_WHITE : C_LGREY;
        if (m_step_locks(c, s) || c->t[s].func)
            return FD_TRACK_COL[t];
        if (C.spage[t] >= c->pages)
            return C_DGREY;
        return in ? FD_TRACK_DIM[t] : C_DGREY;
    }
}

void leds_update(uint32_t now)
{
    const int blink = (int)((now / 250u) & 1u), fast = (int)((now / 90u) & 1u), t = C.trk;
    const int shift = c_shift() && !(C.toggle.down && !C.toggle.held && !C.toggle.used);
    fd_target g;
    int i;
    kit_glow(now);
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
        if (c_stut(C.trk) >= 0) {                       /* STUTTER's page: every pad holds it; its track's colour, dim, bright while it repeats, a pad held white */
            const int on = P.t[C.trk].insp[c_stut(C.trk)][0] > 0.5f;
            led_send(0, N_PAD0 + i, c_stut_held(i) ? C_WHITE : on ? FD_TRACK_COL[C.trk] : FD_TRACK_DIM[C.trk]);
            continue;
        }
        if (kit_pad_rgb(i, now, rgb)) led_rgb(0, N_PAD0 + i, rgb[0], rgb[1], rgb[2]);
        else led_send(0, N_PAD0 + i, pad_led(i, blink));
    }
    for (i = 0; i < 16; i++) {
        led_send(0, N_STEP0 + i, step_led(i, blink, fast, shift));
        /* the icon under a step: lit when the step is a function (R6) */
        led_send(1, CC_STEP_ICON0 + i, (uint8_t)((shift && c_shift_live(i)) || c_shift_open(i) ? 124 : 0));       /* .. and while what it opened is open */
    }
    for (i = 0; i < 8; i++) {                           /* a knob in use is lit (R4), as bright as its value */
        static const uint8_t LV[4] = { C_DGREY, C_GREY, C_LGREY, C_WHITE };
        /* in a list or on a page a shortcut opened the knobs are not the device's: lit blue, not white (docs/M0-AUDIT.md 91) */
        static const uint8_t MB[4] = { 40, 96, 170, 255 };
        const int menu = C.ov || C.tset || C.pads_view || C.mixer || C.macv || C.mapv;
        float v;
        int k;
        if (C.ov) {                                     /* a list: knob 1 is the chosen row's value, where it has one */
            if (C.ov == OV_NAME && (i == 0 || i == 7)) {     /* a name: knob 1 its letter, knob 8 names made up */
                led_rgb(1, CC_KNOB1 + i, MB[2] / 6, MB[2] / 2, MB[2]);
            } else if (i == 0 && c_ov_knob(&v)) {
                k = (int)(v * 4);
                k = MB[k < 0 ? 0 : k > 3 ? 3 : k];
                led_rgb(1, CC_KNOB1 + i, k / 6, k / 2, k);
            } else
                led_send(1, CC_KNOB1 + i, C_OFF);
            continue;
        }
        if (!c_target(i, &g)) {
            led_send(1, CC_KNOB1 + i, C_OFF);
            continue;
        }
        if (C.mapv && !C.macv && C.mode == MODE_NOTE && !C.mixer && C.indev[t]) {      /* the mapping view: a knob is as bright as its value follows the source; one that cannot is dark */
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
        if (C.mode == MODE_SESSION) {
            const int sc = C.scene_top + i;
            int tt, any = 0;
            for (tt = 0; tt < FD_NT; tt++)
                any |= c_clip_has(tt, sc);
            v = c_scene_playing(sc) ? C_GREEN : any ? C_GREY : C_OFF;
        } else {
            const int bank = shift ? !C.bank : C.bank, tt = bank * 4 + i;     /* Shift held: the other bank's colours */
            if (C.trkb[i].down && !shift) v = C_WHITE;
            else if (P.t[tt].solo) v = C_BLUE;
            else if (tt == t) v = C_WHITE;
            else if (t % 4 == i && !shift) v = C_LGREY;                       /* selected, in the other bank */
            else v = P.t[tt].mute ? FD_TRACK_DIM[tt] : FD_TRACK_COL[tt];
        }
        led_send(1, CC_TRACK1 - i, v);
    }
    led_send(1, CC_SHIFT, white(C.shift.down || C.shift_latch));
    led_send(1, CC_MODE, white(C.mode == MODE_SESSION || C.toggle.down));
    led_send(1, CC_BACK, (uint8_t)(C.ov || C.grab || C.macv || C.mapv || C.mixer || C.trig_view || C.pads_view || C.tset || C.loop_latch || (C.mode == MODE_NOTE && C.indev[t]) ? 64 : 6));
    led_send(1, CC_CAPTURE, (uint8_t)(C.ov == OV_NAME || (!C.ov && q_capture_n(t)) ? C_WHITE : 0));     /* .. and while it holds notes played and not recorded (docs/M0-AUDIT.md 99) */
    /* Sampling: lit while its mode is up, red while a recording runs; dim on an audio track, where it has a job (R4) */
    led_send(1, CC_SAMPLE, (uint8_t)(c_rec_busy() ? C_RED : C.sampling || C.grab ? C_WHITE : P.t[t].type == TY_AUDIO ? C_DGREY : C_OFF));
    led_send(1, CC_MUTE, white(C.mute.down || P.t[t].mute));
    led_send(1, CC_COPY, white(C.copy.down || (C.cb_armed && blink)));
    led_send(1, CC_DELETE, white(C.del.down || C.ov == OV_NAME));
    led_send(1, CC_UNDO, 16);
    led_send(1, CC_LOOP, (uint8_t)(C.mode != MODE_NOTE ? 0 : Q.fill ? (fast ? 124 : 16) : C.loop_latch ? 124 : C.loop.down ? 64 : 16));
    {
        const int kit = P.t[t].type == TY_KIT && C.mode == MODE_NOTE && !c_held_steps(0), b2 = (P.t[t].pad_sel & 16) != 0;
        const int banks = kit && !c_loop_mode() && !C.sampling && !C.ov;       /* a kit's two banks: lit toward the one there is to go to */
        led_send(1, CC_PLUS, (uint8_t)(kit ? (banks && !b2 ? 16 : 0) : 16));
        led_send(1, CC_MINUS, (uint8_t)(kit ? (banks && b2 ? 16 : 0) : 16));
    }
    if (C.ov == OV_NAME) {
        led_send(1, CC_LEFT, (uint8_t)(C.nm_ok ? 16 : 0)), led_send(1, CC_RIGHT, (uint8_t)(C.nm_ok ? 0 : 16));
        led_send(1, CC_PLAY, (uint8_t)(Q.playing ? C_GREEN : C_GREY));
        led_send(1, CC_REC, (uint8_t)(Q.rec ? C_RED : C_DRED));
        return;
    }
    led_send(1, CC_LEFT, (uint8_t)(C.mode == MODE_SESSION ? (t > 0 ? 16 : 0) : C.spage[t] > 0 ? 16 : 0));
    led_send(1, CC_RIGHT, (uint8_t)(C.mode == MODE_SESSION ? (t < FD_NT - 1 ? 16 : 0) : C.spage[t] < FD_NPAGE - 1 ? 16 : 0));
    led_send(1, CC_PLAY, (uint8_t)(Q.playing ? C_GREEN : C_GREY));
    led_send(1, CC_REC, (uint8_t)(Q.rec ? C_RED : C_DRED));
}
