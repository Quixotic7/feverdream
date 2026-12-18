/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* The control layer (core/ctl_core.c), its part: the FM-1 control surface.
 * What the parts share is in core/ctl_int.h */
#include "ctl_int.h"

/* ------------------------------------------------------------------ the FM-1 control surface (core/fm1.c) */
/* What the FM-1's views ask of the controls that the Move's own buttons have no number for: a command as the controls
 * give one (a refusal shown and said as theirs is), a device's value, and the track's macros */
int c_fm1_cmd(int op, int t, int c, int a, int b, int d, float v) { return cmd(op, t, c, a, b, d, v); }
/* One event of the FM-1 (fm1_event) is one gesture, as one of c_midi is (465, 470): on 1 begins it, 0 ends it; knob the FM-1's knob
 * it turns, else -1 (a REC_BUSY refusal of a knob said at most once a second, by refused's own rule). A REC_BUSY refusal in it holds
 * back the rest of its words, the FM-1's own by c_fm1_hush (docs/M0-AUDIT.md 477) */
void c_fm1_ev(int on, int knob) { g_ev = on, g_hush = 0, g_enc_now = on && knob >= 0 && knob < 16 ? 16 + knob : -1; }
int c_fm1_hush(void) { return g_hush; }
int c_fm1_param(int t, int dv, int id, float v) { return param(t, dv, id, v, -1); }
void c_fm1_macros(void) { mac_enter(); }
/* the FM-1's map, round 2 (docs/mockups/fm1, 13 December 2026): F1 + a second black key puts the device copied there;
 * F3 (OCT- and OCT+ together) ends every note now; CHORALROOT's chord keys from its layout on the keys */
void c_fm1_dev_paste(int dv)
{
    const int ins = DV_INS_SLOT(dv), mfx = DV_MFX_SLOT(dv), mod = DV_MOD_SLOT(dv);
    dev_paste(ins >= 0 ? ins : mfx >= 0 ? FD_PLACE_MFX + mfx : mod >= 0 ? FD_PLACE_MOD + mod : -1);
}
void c_fm1_panic(void)
{
    for (int t = 0; t < FD_NT; t++)
        q_hush(t);
    say("All notes off");
}
void c_fm1_cr_key(int t, int sl, int i, int down) { cr_key(t, sl, i, down); }
void c_fm1_dev_power(int dv) { device_power(dv); }
/* the FM-1's PRESETS among the returns (the fifth read, docs/M0-AUDIT.md 379): RETURN A, RETURN B, the MASTER chosen as the Move's own track buttons
 * choose them there, said as they say it; on a strip's mixer page, that strip's page. The hidden track's choice (C.trk) is never changed */
void c_fm1_sx_choose(int s)
{
    s = clampi(s, 0, 2);
    if ((C.mode == MODE_SESSION || C.mixer) && C.spg >= SP_RA && C.spg <= SP_MASTER)     /* (a strip's mixer page: the next strip's page) */
        C.spg = SP_RA + s;
    else
        C.strk = s;
    if (!C.sxin[s])
        C.sxin[s] = 1, C.sxsel[s] = (uint8_t)c_sx_box_at(s, c_sx_first(s));     /* (first in, on its first box, as the button's) */
    sx_page_say(s);
}
/* The FM-1's one way to Note Mode, as a quick click on Note/Session puts it, with no click (with Shift held or latched a click is Shift + Note,
 * which flips the returns' view: the fifth read F8, docs/M0-AUDIT.md 377). keep 1: whose view it is kept (the returns' view as it is); 0:
 * the FM-1's white key with the Move on a tracks' mixer page (TRACK, LEVEL, PAN, SEND A, SEND B, either bank; Session Mode, or Note Mode with
 * the mixer up: BETA-18-REVIEW-4 Y6, docs/M0-AUDIT.md 349): the step is the chosen track's, as the FM-1 shows it, so the returns' view is let
 * go and Note Mode is the track's (there the click flips the mixer's bank and the key would be the mixer's S1 or S2) */
void c_fm1_note_mode(int keep)
{
    C.mixbank = 0;
    view_reset();
    if (!keep)
        C.sview = 0;
    C.mode = MODE_NOTE;
    C.mixer = 0, C.mix_from = 0;                        /* (the mixer shut here is not to send the Move back to Session Mode later, as Back's closing forgets it: F7, 376) */
    say_view();
}
/* the FM-1's TRACK among the returns (BETA-18-REVIEW-4 Y2, docs/M0-AUDIT.md 341): a return's or the master's box, as a track's device:
 * the Move's own code for a strip's effect or modulator, the same as its press with Mute held, its options' PASTE, REPLACE and LOAD */
void c_fm1_sx_paste(int s, int box) { sx_dev_paste(s, box >= 1 && box <= m_sx_n(&P, s) ? box - 1 : -1); }
void c_fm1_sx_power(int s, int box)
{
    const int ms = sxb_mod(s, box);
    if (ms >= 0) {
        if (cmd(FC_MOD, FD_NT + s, -1, 3, ms, P.sxm[s].modoff >> ms & 1, 0))
            say("%s %d %s", FD_MOD_NAME[P.sxm[s].mod[ms] % MO_N], ms + 1, P.sxm[s].modoff >> ms & 1 ? "off" : "on");
    } else if (box >= 1 && box <= m_sx_n(&P, s) && sx_fx(s, 3, box - 1, m_sx_off(&P, s, box - 1) ? 1.0f : 0.0f))
        say("%s %s", m_sx_dev(&P, s, box - 1)->say, m_sx_off(&P, s, box - 1) ? "off" : "on");
}
int c_fm1_sx_list(int s, int box, int presets)
{
    if (box < 1 || box > m_sx_n(&P, s))                 /* a modulator: a return's has no list to replace it with (a new one goes after the others, 248) */
        return 0;
    C.sxsel[s] = (uint8_t)box, C.sxin[s] = 1;
    C.fx_at = box - 1, C.fx_sx = (int8_t)(s + 1);
    if (presets) lib_open(0, box - 1);
    else ov_open(OV_FX);
    if (!C.ov)
        C.fx_sx = 0;
    return C.ov != OV_NONE;
}
int c_fm1_browse(int tab, int s)
{
    /* the FM-1's BROWSE, its tabs (the mock-up's): 0 SYNTHS, what the track's instrument can be; 1 KITS; 2 FX, one
     * more effect at the end of the chain; 3 MIDI FX, one more MIDI effect; 4 PRESETS, the instrument's (the Move's
     * own lists) */
    const int ty = T()->type;
    if (C.ov)
        C.ov = OV_NONE;
    trk_lists();                                        /* (the track's lists, 284) */
    if (s >= 0 && s < 3 && tab == 2) {                  /* among the returns (s): the return's own effects list, its + at the end of its chain, never the
                                                         * hidden track's (the fifth read, docs/M0-AUDIT.md 378) */
        if (m_sx_n(&P, s) >= FD_NINS) {
            msg("NO ROOM", "FOR EFFECTS");
            return 0;
        }
        C.fx_at = -2 - s;
        ov_open(OV_FX);
        return C.ov != OV_NONE;
    }
    if (s >= 0 && s < 3) {                              /* the other tabs among the returns: refused, no list, nothing reaches the hidden track (the design session's words, 378) */
        static const char *const SHORT[5] = {"NO SYNTH", "NO KIT", "", "NO MIDI FX", "NO PRESET"}, *const WHAT[5] = {"A SYNTH", "A KIT", "", "A MIDI EFFECT", "A TRACK'S PRESET"};
        const int k = tab < 0 || tab > 4 ? 0 : tab;
        toast(SHORT[k], c_lo_on());
        say("%s HOLDS EFFECTS AND MODULATORS ONLY. %s IS NEITHER", s == 0 ? "RETURN A" : s == 1 ? "RETURN B" : "MASTER", WHAT[k]);
                                                        /* (no colon: the Move's voice takes a text with one for a value, which the next words
                                                         * replace or drop; a refusal is always spoken, the sixth review R2, 401) */
        return 0;
    }
    switch (tab) {
    case 0: if (ty == TY_SYNTH) ov_open(OV_ENGINE); else ov_open(OV_TYPE); break;
    case 1: lib_open(1, -1); break;
    case 2: C.fx_at = -1, ov_open(OV_FX); break;
    case 3: C.fx_at = -1, ov_open(OV_MFX); break;
    default: lib_open(0, -1); break;
    }
    return C.ov != OV_NONE;
}
int c_fm1_dev_list(int dv, int presets)
{
    /* a device's key held on the FM-1: ALGORITHM opens what can take its place, PRESETS its presets; the Move's own
     * lists, as its options' REPLACE and LOAD PRESET open them. 0: that device has no such list */
    const int t = C.trk, ins = DV_INS_SLOT(dv), mfx = DV_MFX_SLOT(dv), mod = DV_MOD_SLOT(dv), ty = T()->type;
    C.dev[t] = dv, C.indev[t] = 0;
    trk_lists();                                        /* (the track's device: its lists are the track's, 284) */
    if (presets) {
        if (ins >= 0) lib_open(0, ins);
        else if (mfx >= 0) lib_open(0, FD_PLACE_MFX + mfx);
        else if (dv == DV_SOUND && (ty == TY_SYNTH || ty == TY_SAMPLER)) lib_open(0, -1);
        else if (dv == DV_SOUND && ty == TY_KIT) lib_open(1, -1);
        else return 0;
        return C.ov != OV_NONE;
    }
    if (ins >= 0) C.fx_at = ins, ov_open(OV_FX);
    else if (mfx >= 0) C.fx_at = mfx, ov_open(OV_MFX);
    else if (mod >= 0) C.fx_at = mod, ov_open(OV_MOD);
    else if (dv == DV_SOUND && ty == TY_SYNTH) ov_open(OV_ENGINE);
    else if (dv == DV_SOUND) ov_open(OV_TYPE);
    else return 0;
    return C.ov != OV_NONE;
}
