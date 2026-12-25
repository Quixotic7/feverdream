/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* The control layer (core/ctl_core.c), its part: the sequencers and the tools, and a name being written.
 * What the parts share is in core/ctl_int.h */
#include "ctl_int.h"

/* ------------------------------------------------------------------ the sequencers, and the tools (7.6, 11) */
int tools_sound(void) { return c_lo() < FD_NT && T()->type == TY_AUDIO; }     /* the lane owner's clip is of sound: the belt holds SLICE TO KIT alone (a return's never: 278) */
const char *const TOOL_NAME[TOOL_N] = { "EUCLID", "ROTATE", "SHIFT", "REVERSE", "INVERT", "DENSITY", "QUANTIZE", "SLICE TO KIT" };
/* (SLICE TO KIT's amount is the count as a power of two: 1 to 5 are 2 to 32 slices) */
const int8_t TOOL_LO[TOOL_N] = { 1, -15, -15, 0, 0, 0, 0, 1 }, TOOL_HI[TOOL_N] = { 16, 15, 15, 0, 0, 100, 0, 5 }, TOOL_DEF[TOOL_N] = { 4, 1, 1, 0, 0, 50, 0, 3 };
int c_tool_at(int i) { return tools_sound() ? TOOL_SLICE : i < 0 ? 0 : i >= TOOL_SLICE ? TOOL_SLICE - 1 : i; }
int c_tool_has_amount(int tool) { return tool >= 0 && tool < TOOL_N && TOOL_LO[tool] != TOOL_HI[tool]; }
static int tool_amount(int tool) { return C.tool_amt[tool] ? C.tool_amt[tool] - 1000 : TOOL_DEF[tool]; }     /* (kept one thousand up: 0 is "not turned yet") */
void c_tool_text(int tool, char *out, int cap)
{
    tool = tool < 0 ? 0 : tool >= TOOL_N ? TOOL_N - 1 : tool;
    if (!c_tool_has_amount(tool)) snprintf(out, (size_t)cap, "%s", TOOL_NAME[tool]);
    else if (tool == TOOL_SLICE) snprintf(out, (size_t)cap, "SLICE TO KIT %d", 1 << tool_amount(tool));
    else if (tool == TOOL_ROTATE || tool == TOOL_SHIFT) snprintf(out, (size_t)cap, "%s %+d", TOOL_NAME[tool], tool_amount(tool));
    else snprintf(out, (size_t)cap, "%s %d", TOOL_NAME[tool], tool_amount(tool));
}
/* An audio clip's stretch cut into n equal slices, a pad each of a kit, with a clip of notes there that plays them in
 * order (docs/M0-AUDIT.md 122, as the page's SLICE TO KIT). The press asks which track (docs/M0-AUDIT.md 128): one
 * that holds nothing becomes a kit; a kit's first pads are given the slices, and what they held is replaced */
static int slice_ok(int n)
{
    const fd_clip *cl = c_trk_clip();
    if (T()->type != TY_AUDIO || !cl->au) {
        toast("NO SOUND", "IN THE CLIP");
        say("The chosen clip holds no sound to slice");
        return 0;
    }
    if (cl->len % n) {
        toast("LENGTH", "NOT EVEN");
        say("The clip lasts %d steps, which %d slices do not divide evenly. Turn knob 1 for another count", cl->len, n);
        return 0;
    }
    return 1;
}
void slice_to_kit(int n, int to)
{
    const int t = C.trk, c = c_lo_sel(C.trk), was = P.t[to].type;
    const fd_clip *cl = &T()->clip[c];
    int c2 = c, i;
    if (!slice_ok(n))
        return;
    if (was != TY_EMPTY && was != TY_KIT) {
        toast("NOT A KIT", "");
        say("The slices go onto a kit, or a track that holds nothing. Track %d is neither", to + 1);
        return;
    }
    if (c_clip_has(to, c2))                             /* the notes go in the clip's own row there if it is free, else the first that is */
        for (c2 = 0; c2 < FD_NC && c_clip_has(to, c2); c2++)
            ;
    if (c2 == FD_NC) {
        toast("NO EMPTY", "CLIP");
        say("Track %d has no empty clip for the notes. Empty one first", to + 1);
        return;
    }
    cmd(FC_UNDO_MARK, to, c2, 0, 0, 0, 0);
    if (was == TY_EMPTY && !cmd(FC_TRACK_TYPE, to, -1, TY_KIT, 0, 0, 0))
        return;
    for (i = 0; i < n; i++)
        if (!cmd(FC_AUDIO_SLICE, t, c, to, i, n * 256 + i, 0))
            return;
    cmd(FC_CLIP_LEN, to, c2, cl->len, 0, 0, 0);
    for (i = 0; i < n; i++) {
        cmd(FC_NOTE_TOGGLE, to, c2, i * cl->len / n, 36 + i, 0, 0);
        cmd(FC_NOTE_SET, to, c2, i * cl->len / n, 36 + i, 100, (float)(cl->len / n));
    }
    toast("SLICED", "TO A KIT");
    say("Clip %d is %d slices on the first pads of track %d, %s, and clip %d there plays them in order", c + 1, n, to + 1, was == TY_EMPTY ? "a new kit" : "its kit", c2 + 1);
}
/* The tool in the middle of the belt, done once to the chosen clip's loop. A kit's tools work on the chosen pad's row.
 * On any other track ROTATE, SHIFT, REVERSE and thinning work on every note; EUCLID and INVERT need one row of notes,
 * and take the note played last */
void tool_apply(int tool)
{
    const int t = C.trk, sx = c_lo() >= FD_NT, kit = !sx && T()->type == TY_KIT, row = tool == TOOL_EUCLID || tool == TOOL_INVERT;
    const int pitch = sx ? (row || tool == TOOL_DENSITY ? 60 : -1) : kit ? kit_pitch() : row ? (C.nlast[t] ? C.last[t][0] : -1) : -1, amt = tool_amount(tool);     /* (a return's steps: one row, the pitch its SEQ's tools give it, 278) */
    char what[24], nm[16] = "";
    if (tool == TOOL_SLICE) {                           /* which track: the list of the others, opened on the first that holds nothing */
        if (!slice_ok(1 << amt))
            return;
        C.trkto_for = 1 << amt;
        ov_open(OV_TRKTO);
        return;
    }
    if (!sx && c_tumbling(t)) {
        msg("TOOLS WORK", "ON STEPS");
        return;
    }
    if (tool == TOOL_QUANT) {                           /* every note onto its step (it was Shift + Step 16 itself) */
        keep("QUANTIZE");
        if (clip(FC_CLIP_OP, 2, 0, 0, 0))
            msg("CLIP", "QUANTIZED");
        return;
    }
    if (row && pitch < 0) {
        msg("PLAY A", "NOTE FIRST");
        return;
    }
    keep(TOOL_NAME[tool]);
    if (!clip(FC_STEP_TOOL, tool, pitch, amt, 0))
        return;
    c_tool_text(tool, what, sizeof what);
    if (pitch >= 0 && !kit && !sx)
        c_note_name(t, pitch, 1, nm, sizeof nm);
    toast(what, "DONE");
    say("%s, done%s%s", what, nm[0] ? ", on " : kit ? ", on the chosen pad" : "", nm);
}

/* a device of the chain switched off, or on again: Mute and a press of the wheel, or the effect's own list */
void device_power(int dv)
{
    const int t = C.trk, slot = DV_INS_SLOT(dv), off = c_dev_off(t, dv);
    const char *name = dev_of(t, dv)->name;
    if (DV_MFX_SLOT(dv) >= 0) {                         /* a MIDI effect: off, it passes notes as they came */
        if (cmd(FC_MIDI_FX, t, -1, 3, DV_MFX_SLOT(dv), off, 0))
            msg(name, off ? "ON" : "OFF");
        return;
    }
    if (DV_MOD_SLOT(dv) >= 0) {                         /* a modulator: off, what follows it stands still at its knob */
        char b[16];
        snprintf(b, sizeof b, "%s %d", name, DV_MOD_SLOT(dv) + 1);
        if (cmd(FC_MOD, t, -1, 3, DV_MOD_SLOT(dv), off, 0))
            msg(b, off ? "ON" : "OFF");
        return;
    }
    if (dv != DV_SEQ && dv != DV_SOUND && slot < 0)
        return;
    if (cmd(FC_DEVICE_POWER, t, -1, dv == DV_SEQ ? 0 : dv == DV_SOUND ? 1 : 2 + slot, off, 0, 0))
        msg(name, off ? "ON" : "OFF");
}
/* a modulator taken out, with what followed it: Delete and a press of the wheel, or its own list. Undo brings both back */
void mod_remove(int slot)
{
    const int t = C.trk;
    char name[16];
    int s;
    if (slot < 0 || slot >= m_mod_n(&P.t[t]))
        return;
    snprintf(name, sizeof name, "%s %d", FD_MOD_NAME[P.t[t].mod[slot]], slot + 1);
    if (!cmd(FC_MOD, t, -1, 0, slot, 0, 0))
        return;
    for (s = 0; s < FD_NMOD; s++)                       /* those after it moved up a slot: none keeps another's page */
        C.page[t][DV_MOD1 + s] = 0;
    if (C.map_src[ML_MOD] == slot && C.mapv == ML_MOD + 1)
        C.mapv = 0;                                     /* the one being mapped is gone: so is the mapping view */
    if (C.map_src[ML_MOD] > slot)
        C.map_src[ML_MOD]--;                            /* the one after it, in its new slot */
    else if (C.map_src[ML_MOD] >= m_mod_n(&P.t[t]))
        C.map_src[ML_MOD] = 0;
    if (DV_MOD_SLOT(C.dev[t]) >= 0) {                   /* the wheel: on the one now in its slot; the last if it was last; MIX if none is left */
        const int n = m_mod_n(&P.t[t]);
        C.dev[t] = n ? DV_MOD1 + (slot < n ? slot : n - 1) : DV_MIX, C.indev[t] = 0;
    }
    chain_fix();
    msg(name, "REMOVED");
}
/* an effect taken out of the chain: Delete and a press of the wheel, or its own list. Undo brings it back */
void fx_remove(int slot)
{
    const int t = C.trk;
    char name[16];
    int s;
    if (slot < 0 || slot >= m_insert_n(&P.t[t]))
        return;
    snprintf(name, sizeof name, "%s", dev_insert(P.t[t].ins[slot])->name);
    if (!cmd(FC_INSERT_SET, t, -1, slot, IN_NONE, 0, 0))
        return;
    for (s = 0; s < FD_NINS; s++)                       /* the effects after it moved up a place: none keeps another's page */
        C.page[t][DV_OF_SLOT(s)] = 0;
    chain_fix();
    msg(name, "REMOVED");
}

/* a MIDI effect taken out of the zone: Delete and a press of the wheel, or its own list. Undo brings it back */
void mfx_remove(int slot)
{
    const int t = C.trk;
    char name[16];
    int s;
    if (slot < 0 || slot >= m_mfx_n(&P.t[t]))
        return;
    snprintf(name, sizeof name, "%s", dev_mfx(P.t[t].mfx[slot])->name);
    if (!cmd(FC_MIDI_FX, t, -1, 0, slot, 0, 0))
        return;
    for (s = 0; s < FD_NMFX; s++)
        C.page[t][DV_MFX1 + s] = 0;
    chain_fix();
    msg(name, "REMOVED");
}

/* The person's own presets and kits (docs/M0-AUDIT.md 44). They are files, and no file is read or written under the
 * lock these controls work under: the list is read here as the sample browser's is, a folder's names only; the saving,
 * the loading and the forgetting are asked of app.c (C.lib_ask), which says what came of it (c_lib_done). A preset is
 * kept by its device's kind, so the list for a device shows the presets that fit it. */
static void lib_folder(int kit, int place)
{
    if (kit) snprintf(C.lib_sub, sizeof C.lib_sub, "%s", kit == 2 ? (T()->type == TY_SYNTH ? "synth-chains" : "chains") : "kits");     /* 2: chains, kits with the track's effects (docs/M0-AUDIT.md 138); a synth's in a folder of their own (139) */
    else snprintf(C.lib_sub, sizeof C.lib_sub, "presets/%.30s", place_dev(place)->name);
}
/* The Move's own kits (docs/M0-AUDIT.md 64), listed after the person's: a row is the kit's folder and file among
 * them ("Electronic/808 Kit.json"), folder by folder, each A to Z. n: the rows there are already; how many there are now */
static int lib_movekits(int n)
{
    static char dirs[8][160];
    static uint8_t kd[8], kf[NBROWSE];
    const int nd = so_lib_dir(2, "", dirs, kd, 8);
    int i, j;
    for (i = 0; i < nd && n < NBROWSE; i++) {
        int got, keep = 0;
        if (kd[i] != 1)
            continue;
        got = so_lib_dir(2, dirs[i], C.browse + n, kf, NBROWSE - n);
        for (j = 0; j < got; j++)
            if (kf[j] == 2 && strlen(dirs[i]) + strlen(C.browse[n + j]) < 150) {
                char rel[160];
                snprintf(rel, sizeof rel, "%s/%s", dirs[i], C.browse[n + j]);
                snprintf(C.browse[n + keep++], 160, "%s", rel);
            }
        n += keep;
    }
    return n;
}
/* A device copied and pasted (docs/M0-AUDIT.md 127), as the page's Copy does it: the device is written as a preset's
 * text and kept, and pasting loads that preset. place: an effect's place in the chain; under 0 the track's sound, which
 * on a kit is the chosen pad. Copy + a press of the wheel copies; COPY and PASTE are in every device's list */
/* EQ 8's switches in its Shift list (10.7), rows 9 to 13: MODE, EDIT, ADAPT Q, OVERSAMPLE, SPECTRUM. A press steps one
 * on and the list stays; knob 1 turns it, one in six clicks */
static const int E8SW_AT[5] = { E8_MODE, E8_EDIT, E8_ADQ, E8_OS, E8_SPEC }, E8SW_MAX[5] = { 2, 1, 1, 1, 2 };
int fxo_kind(void) { return C.fx_sx ? m_sx_kind(&P, C.fx_sx - 1, C.fx_at & (FD_NINS - 1)) : P.t[C.trk].ins[C.fx_at & (FD_NINS - 1)]; }     /* the effect the options list is on: a track's or a strip's (264) */
static const int16_t *fxo_blob(void) { return C.fx_sx ? P.xblob[C.fx_sx - 1][C.fx_at & (FD_NINS - 1)] : P.t[C.trk].iblob[C.fx_at & (FD_NINS - 1)]; }
static int fx_eq8(void) { return fxo_kind() == IN_EQ8; }
int fxopt_n(void) { return 9 + (fx_eq8() ? 5 : 0); }     /* an effect's list, before its COPY and PASTE: MACRO MAP on every track (docs/DEVICES-PLAN.md 7.4), and the track's MACROS (9.2); EQ 8's switches */
void e8sw_text(int row, char *out, int cap)
{
    static const char *const NM[5] = { "MODE", "EDIT", "ADAPT Q", "OVERSAMPLE", "SPECTRUM" };
    const int16_t *B = fxo_blob();
    const int k = row - 9, v = B[E8SW_AT[k]], mode = B[E8_MODE];
    const char *w = k == 0 ? (v == 2 ? "M/S" : v == 1 ? "L/R" : "STEREO") : k == 1 ? (mode == 0 ? "-" : mode == 1 ? (v ? "RIGHT" : "LEFT") : (v ? "SIDE" : "MID"))
                  : k == 4 ? (v == 2 ? "POST" : v == 1 ? "PRE" : "OFF") : v ? "ON" : "OFF";
    snprintf(out, (size_t)cap, "%s: %s", NM[k], w);
}
void e8sw_step(int row, int n)
{
    const int sl = C.fx_at & (FD_NINS - 1), k = row - 9, m = E8SW_MAX[k] + 1;
    const int16_t *B = fxo_blob();
    char b[32];
    if (k == 1 && !B[E8_MODE]) {
        say("EDIT has no other set in STEREO");
        return;
    }
    cmdq(FC_DEV_BLOB, C.trk, -1, C.fx_sx ? m_sx_dv(&P, C.fx_sx - 1, sl) : DV_OF_SLOT(sl), E8SW_AT[k], ((B[E8SW_AT[k]] + n) % m + m) % m, 0, 0, 0, 0);
    e8sw_text(row, b, sizeof b);
    say("%s", b);
}
void dev_copy(int place)
{
    const int t = C.trk, ty = T()->type;
    char name[16], *text;
    size_t n = 0;
    if (place < 0 && (ty == TY_AUDIO || ty == TY_EMPTY)) {
        toast("NOTHING", "TO COPY");
        say(ty == TY_AUDIO ? "An audio track's player is not copied by itself. Copy one of its effects" : "This track holds no device to copy");
        return;
    }
    snprintf(name, sizeof name, "%.15s", place >= 0 ? place_dev(place)->name : ty == TY_KIT ? c_pad_name(t, T()->pad_sel & (FD_NPAD - 1)) : dev_of(t, DV_SOUND)->name);
    text = st_preset_text(&P, t, place, m_cur_slot(T()), name, &n);
    if (!text) {
        toast("NOTHING", "TO COPY");
        say("There is no device there to copy");
        return;
    }
    free(C.dcb), cb_unarm();
    C.dcb = text, C.dcb_n = (int)n;
    C.dcb_kind = place >= FD_PLACE_MOD ? DC_MOD : place >= FD_PLACE_MFX ? DC_MFX : place >= 0 ? DC_FX : ty == TY_KIT ? DC_PAD : ty == TY_SAMPLER ? DC_SAMPLER : DC_SYNTH;
    C.dcb_what = place >= FD_PLACE_MOD ? T()->mod[(place - FD_PLACE_MOD) & (FD_NMOD - 1)] : place >= FD_PLACE_MFX ? T()->mfx[(place - FD_PLACE_MFX) & (FD_NMFX - 1)] : place >= 0 ? T()->ins[place & (FD_NINS - 1)] : T()->engine;
    snprintf(C.dcb_name, sizeof C.dcb_name, "%s", name);
    toast(name, "COPIED");
    say("%s copied%s. Paste is in a device's list: Shift and a press of the wheel", name, C.dcb_kind == DC_PAD ? ", the chosen pad" : "");
}
void sx_dev_copy(int s, int pl)                 /* a strip's effect onto the device clipboard, as a track's effect (264) */
{
    char name[16], *text;
    size_t n = 0;
    snprintf(name, sizeof name, "%.15s", m_sx_dev(&P, s, pl)->name);
    if (!(text = st_preset_text(&P, FD_NT + s, pl, 0, name, &n))) {
        toast("NOTHING", "TO COPY");
        say("There is no effect there to copy");
        return;
    }
    free(C.dcb), cb_unarm();
    C.dcb = text, C.dcb_n = (int)n, C.dcb_kind = DC_FX, C.dcb_what = m_sx_kind(&P, s, pl);
    snprintf(C.dcb_name, sizeof C.dcb_name, "%s", name);
    toast(name, "COPIED");
    say("%s copied", name);
}
void sx_dev_paste(int s, int pl)                /* the device clipboard onto a strip's effect, as a track's PASTE row does (264) */
{
    int a = -1;
    if (!C.dcb) {
        toast("NOTHING", "COPIED");
        say("Nothing is copied yet. Copy and a press of the wheel copies the chosen device");
        return;
    }
    if (C.dcb_kind != DC_FX) {                         /* a return or the master holds effects only: the engine says why, as a track's refusals are */
        toast("EFFECTS", "ONLY");
        say("%s holds effects only: %s is not one", sx_name(s), C.dcb_name);
        return;
    }
    if (pl >= 0 && pl < m_sx_n(&P, s) && m_sx_kind(&P, s, pl) == C.dcb_what)
        a = pl;                                         /* into the effect it was opened on when that is its kind; else one more at the end of the chain */
    if (!cmdq(FC_PRESET_LOAD, FD_NT + s, -1, -1, a, 0, 0, 0, C.dcb, C.dcb_n)) {
        refused();
        return;
    }
    toast(C.dcb_name, "PASTED");
    say("%s pasted on %s%s", C.dcb_name, sx_name(s), a < 0 ? ", at the end of its effects" : "");
}
void dev_paste(int place)
{
    const int t = C.trk, ty = T()->type;
    int a = -1;
    if (!C.dcb) {
        toast("NOTHING", "COPIED");
        say("Nothing is copied yet. Copy and a press of the wheel copies the chosen device");
        return;
    }
    if (C.dcb_kind == DC_FX) {                          /* into the effect it was opened on when that is its kind; else one more at the end of the chain */
        if (place >= 0 && place < FD_PLACE_MFX && T()->ins[place & (FD_NINS - 1)] == C.dcb_what)
            a = place;
    } else if (C.dcb_kind == DC_MFX) {                  /* a MIDI effect: into the one it was opened on when that is its kind; else one more at the end of the zone */
        if (place >= FD_PLACE_MFX && place < FD_PLACE_MOD && T()->mfx[(place - FD_PLACE_MFX) & (FD_NMFX - 1)] == C.dcb_what)
            a = place;
    } else if (C.dcb_kind == DC_MOD) {                  /* a modulator: into the one it was opened on when that is its kind; else one more after the others */
        if (ty == TY_EMPTY) {
            toast("EMPTY", "TRACK");
            say("Track %d is empty: a modulator needs something to move", t + 1);
            return;
        }
        if (place >= FD_PLACE_MOD && T()->mod[(place - FD_PLACE_MOD) & (FD_NMOD - 1)] == C.dcb_what)
            a = place;
    } else if (C.dcb_kind == DC_PAD) {
        if (ty != TY_KIT) {
            toast("NOT A KIT", "");
            say("A pad is copied, and a pad goes on a kit's pad. Track %d is not a kit", t + 1);
            return;
        }
    } else if (ty == TY_AUDIO) {
        toast("AUDIO", "TRACK");
        say("An audio track's clips are sound: it has no instrument to replace");
        return;
    } else if (ty != (C.dcb_kind == DC_SAMPLER ? TY_SAMPLER : TY_SYNTH) || (C.dcb_kind == DC_SYNTH && T()->engine != C.dcb_what)) {
        /* another instrument, or none: the track becomes that instrument first, as one chosen from the list does */
        if (!cmd(FC_TRACK_TYPE, t, -1, C.dcb_kind == DC_SAMPLER ? TY_SAMPLER : TY_SYNTH, C.dcb_kind == DC_SYNTH ? C.dcb_what + 1 : 0, 0, 0))
            return;
        memset(C.page[t], 0, sizeof C.page[t]);
    }
    if (!cmdq(FC_PRESET_LOAD, t, -1, -1, a, 0, 0, 0, C.dcb, C.dcb_n)) {
        refused();
        return;
    }
    toast(C.dcb_name, "PASTED");
    if (C.dcb_kind == DC_PAD) say("%s pasted on pad %d of track %d", C.dcb_name, (T()->pad_sel & (FD_NPAD - 1)) + 1, t + 1);
    else say("%s pasted on track %d, %s%s", C.dcb_name, t + 1, T()->name, C.dcb_kind == DC_FX && a < 0 ? ", at the end of its effects" : C.dcb_kind == DC_MOD && a < 0 ? ", after its modulators" : "");
}
void lib_open(int kit, int place)
{
    C.lib_kit = kit, C.lib_place = place, C.sure = 0, C.lib_rel[0] = 0, C.lib_fxat = -1, C.lib_fxt = C.trk;
    C.kit_prev = 0, C.lib_land = 0, C.lib_prev = 0;
    lib_folder(kit, place);
    C.nbrowse = C.lib_mine = st_lib_list(C.lib_sub, kit, C.browse, NBROWSE);
    C.lib_conv = 0, C.lib_osub[0] = 0;
    if (kit == 2) {                                     /* racks: the other kind's after the track's own, to be loaded by making the track that kind (7.4) */
        snprintf(C.lib_osub, sizeof C.lib_osub, "%s", T()->type == TY_SYNTH ? "chains" : "synth-chains");
        C.nbrowse += st_lib_list(C.lib_osub, kit, C.browse + C.nbrowse, NBROWSE - C.nbrowse);
        C.lib_fxat = C.nbrowse;                         /* .. then the effects racks, in place of its effects alone (281) */
        C.nbrowse += st_lib_list("fx-chains", kit, C.browse + C.nbrowse, NBROWSE - C.nbrowse);
    }
    if (kit == 1)
        C.nbrowse = lib_movekits(C.nbrowse);
    C.lib_tone = !kit && place < 0 && T()->type == TY_SYNTH && (T()->engine == EN_TONE || (T()->engine >= EN_JUNE && T()->engine < EN_N));
    if (C.lib_tone) {                                   /* FM TONE's: the person's own, FIZZ's sound files among them, then FIZZ's factory sounds. The synths of
                                                         * docs/DEVICES-PLAN.md 5 (JUNE on) the same way: the person's own, then the factory's */
        int i;
        for (i = 0; i < m_preset_n(T()->engine) && C.nbrowse < NBROWSE; i++)
            snprintf(C.browse[C.nbrowse++], 160, "%s", m_preset_name(T()->engine, i));
    }
    C.lib_fxk = 0;
    if (!kit && place >= 0 && place < FD_PLACE_MFX && dev_fx_preset_n(C.fx_sx ? fxo_kind() : T()->ins[place & (FD_NINS - 1)])) {    /* an effect's factory presets, after the person's own (ECHO's CAT DELAY; a strip's effect's too, 264) */
        int i;
        C.lib_fxk = C.fx_sx ? fxo_kind() : T()->ins[place & (FD_NINS - 1)];
        for (i = 0; i < dev_fx_preset_n(C.lib_fxk) && C.nbrowse < NBROWSE; i++)
            snprintf(C.browse[C.nbrowse++], 160, "%s", dev_fx_preset_name(C.lib_fxk, i));
    }
    if (!C.nbrowse) {
        toast(kit == 2 ? "NO RACKS" : kit ? "NO KITS" : "NO PRESETS", "SAVE ONE");
        if (kit == 2) say("There are no racks of yours yet. Save Rack, in the same list, keeps this %s with its devices and macros", T()->type == TY_SYNTH ? "instrument" : "kit");
        else if (kit) say("There are no kits of yours yet. Save Kit, in the same list, keeps this one");
        else say("There are no presets of yours for %s yet. Save As, in the same list, keeps this one", place_dev(place)->say);
        return;
    }
    ov_open(OV_LIB);
}
/* An effects rack's list (281): your effects racks alone, to load on t, a track that holds no rack of another kind (a sampler, an
 * audio track) or FD_NT + s a return or the master */
void lib_open_fx(int t)
{
    C.lib_kit = 2, C.lib_place = -1, C.sure = 0, C.lib_rel[0] = 0, C.lib_osub[0] = 0, C.lib_conv = 0;
    C.kit_prev = 0, C.lib_land = 0, C.lib_prev = 0, C.lib_tone = 0, C.lib_fxk = 0;
    snprintf(C.lib_sub, sizeof C.lib_sub, "fx-chains");
    C.nbrowse = C.lib_mine = st_lib_list(C.lib_sub, 1, C.browse, NBROWSE);
    C.lib_fxat = 0, C.lib_fxt = t;
    if (!C.nbrowse) {
        toast("NO RACKS", "SAVE ONE");
        if (t >= FD_NT) say("There are no effects racks of yours yet. Save Rack, in the same list, keeps %s's effects as one", sx_name((t - FD_NT) % 3));
        else say("There are no effects racks of yours yet. Save FX Rack, on a track with effects, keeps its effects as one");
        return;
    }
    ov_open(OV_LIB);
}
void lib_save_fx(int t)                          /* an effects rack of track or strip t (281), under a name made ready */
{
    C.lib_kit = 2, C.lib_place = -1;
    snprintf(C.lib_sub, sizeof C.lib_sub, "fx-chains");
    snprintf(C.lib_name, sizeof C.lib_name, "FX RACK");
    C.lib_ask = LIB_SAVE_KIT, C.lib_t = t;
}
void lib_save(int kit, int place)                 /* under a name made ready, as Move makes one: what it is, and a number */
{
    C.lib_kit = kit, C.lib_place = place;
    lib_folder(kit, place);
    snprintf(C.lib_name, sizeof C.lib_name, "%.8s", kit == 2 ? "RACK" : kit ? "KIT" : place_dev(place)->name);
    C.lib_ask = kit ? LIB_SAVE_KIT : LIB_SAVE_PRESET, C.lib_t = !kit && C.fx_sx && place >= 0 && place < FD_PLACE_MFX ? FD_NT + C.fx_sx - 1 : C.trk;     /* (a strip's effect: the strip's place, 264) */
}
/* app.c has done what was asked of the projects. One opened is another project altogether: the controls stand where a
 * new one's would, and whatever was half done in the one that was left is let go */
void c_proj_done(int what, int ok, const char *text)
{
    static const char *const DONE[] = { "", "OPENED", "NEW", "COPY KEPT", "FORGOTTEN", "SAVED", "SAVED AS", "SAVED AS", "RENAMED", "NEW", "OPENED", "OPENED" };
    char b[48];
    if (!ok) {
        toast("NOT DONE", "");
        say("%s", text && text[0] ? text : "That could not be done");
        return;
    }
    if (what == PROJ_OPEN || what == PROJ_NEW || what == PROJ_DEMO || what == PROJ_FILE || what == PROJ_SAFE) {
        int t;
        C.sampling = 0, C.rec_seen = 0, C.rnew = 0, C.rec_pad = -1, C.mixer = 0, C.mix_from = 0, C.trig_view = 0, C.pads_view = 0, C.loop_latch = 0, C.ov = OV_NONE;
        C.mapv = C.grab = C.tcb = 0;
        free(C.dcb), C.dcb = 0, C.dcb_kind = DC_NONE;   /* (a device copied names sounds the project it left stores) */
        C.tset = 0;                                     /* (nothing of the hand's on the project before stays: its settings page, where its pitches stood, its last notes) */
        memset(C.pbase, 0, sizeof C.pbase), memset(C.lastsemi, 0, sizeof C.lastsemi), memset(C.nlast, 0, sizeof C.nlast);
        C.cb_n = 0, C.cb_armed = 0, C.ccb_has = 0, C.ccb_wait = 0, C.ccb_cut = 0, C.pcb_has = 0, C.edit_open = 0;
        memset(C.cb_mark, 0, sizeof C.cb_mark), memset(C.step, 0, sizeof C.step), memset(C.spage, 0, sizeof C.spage);
        memset(C.page, 0, sizeof C.page), memset(C.indev, 0, sizeof C.indev);
        for (t = 0; t < FD_NT; t++)
            C.dev[t] = DV_SOUND;
        C.scene_top = 0;
        C.syn_on = 0, C.trk = 0, C.bank = 0;             /* (the project opened says what is chosen in it) */
    }
    proj_show(text, b, sizeof b);
    msg(DONE[what % 12], b);
}
void c_lib_done(int what, int ok, const char *text, int code)
{
    static const char *const DONE[] = { "", "SAVED", "LOADED", "KIT SAVED", "KIT LOADED", "FORGOTTEN", "FORGOTTEN" };
    if (ok && what == LIB_LOAD_KIT && C.lib_prev) {     /* the kit under the wheel is on the pads: played before it is kept (docs/M0-AUDIT.md 99) */
        C.lib_prev = 0, C.kit_prev = 1;
        say("%s, on the pads", text);
        return;
    }
    C.lib_prev = 0;
    const int macs = ok && what == LIB_LOAD_KIT && C.lib_kit == 2 && C.lib_t < FD_NT && strcmp(C.lib_sub, "fx-chains") && c_mac_holds(C.lib_t & (FD_NT - 1), -1);     /* (not an effects rack: a track keeps its own macros, 281) */      /* a rack with a macro that holds a value: the wheel on its MACROS (docs/mockups/move-screen 15) */
    if (macs)
        C.indev[C.lib_t & (FD_NT - 1)] = 0, C.page[C.lib_t & (FD_NT - 1)][DV_MACS] = 0;
    if (ok && what == LIB_LOAD_KIT && C.lib_kit == 2 && C.lib_conv) {      /* the track converted: it is another kind of track now, from its first device */
        const int t = C.lib_t & (FD_NT - 1);
        C.lib_conv = 0, C.dev[t] = DV_SOUND, C.indev[t] = 0;
        memset(C.page[t], 0, sizeof C.page[t]);
        if (macs)
            C.dev[t] = DV_MACS;
        toast("RACK LOADED", text);
        say("Track %d is %s now: %s loaded. Undo brings it all back", t + 1, P.t[t].type == TY_SYNTH ? "a synth" : "a kit", text);
        return;
    }
    C.lib_conv = 0;
    if (macs)
        C.dev[C.lib_t & (FD_NT - 1)] = DV_MACS;
    if (ok) {
        msg(C.lib_kit == 2 && what == LIB_SAVE_KIT ? "RACK SAVED" : C.lib_kit == 2 && what == LIB_LOAD_KIT ? "RACK LOADED" : DONE[what % 7], text);
        if (what == LIB_LOAD_PRESET && C.lib_place < 0)
            C.page[C.lib_t & (FD_NT - 1)][DV_SOUND] = 0;
        return;
    }
    if (code == FD_E_NO_ROOM) toast("TOO MUCH", "TAKE ONE OUT");      /* (by the refused command's code: 496) */
    else toast("NOT DONE", "");
    say("%s", text && text[0] ? text : "That could not be done");
}

/* ------------------------------------------------------------------ a name being written (docs/M0-AUDIT.md 98) */
int name_step(int at, int d)                     /* the place d letters on from byte `at`: a letter past plain ASCII, from the page, is more bytes than one (815) */
{
    const int n = (int)strlen(C.nm);
    for (; d > 0 && at < n; d--)
        for (at++; (C.nm[at] & 0xC0) == 0x80; at++)
            ;
    for (; d < 0 && at > 0; d++)
        for (at--; at > 0 && (C.nm[at] & 0xC0) == 0x80; at--)
            ;
    return at;
}
void name_say(void)
{
    const int n = (int)strlen(C.nm);
    if (C.nm_ok) say("Confirm: %s", C.nm[0] ? C.nm : "no letters");
    else if (C.nm_pos >= n) say("%s, end", C.nm[0] ? C.nm : "No letters");
    else if (C.nm[C.nm_pos] == ' ') say("Space, place %d", C.nm_pos + 1);
    else say("%.*s, place %d", name_step(C.nm_pos, 1) - C.nm_pos, C.nm + C.nm_pos, C.nm_pos + 1);
}
static int name_put(char ch)                            /* that character at the mark: over the letter there, or one more at the end. 0: no room */
{
    const int n = (int)strlen(C.nm);
    if (C.nm_pos >= n) {
        if (n >= (C.nm_for == NM_MACRO ? 12 : 10)) {    /* (a macro's name holds twelve) */
            toast(C.nm_for == NM_MACRO ? "TWELVE LETTERS" : "TEN LETTERS", "IS ALL");
            say(C.nm_for == NM_MACRO ? "A macro's name holds twelve letters" : "A name holds ten letters");
            return 0;
        }
        C.nm_pos = (uint8_t)n, C.nm[n] = ch, C.nm[n + 1] = 0;
    } else {
        const int next = name_step(C.nm_pos, 1);
        memmove(C.nm + C.nm_pos + 1, C.nm + next, strlen(C.nm + next) + 1);
        C.nm[C.nm_pos] = ch;
    }
    C.nm_ok = 0;
    return 1;
}
void name_letter(int d)                          /* the mark's letter, d places on among the wheel's, and round */
{
    const int n = (int)strlen(C.nm), at = C.nm_pos < n ? c_name_at(C.nm[C.nm_pos]) + d : d > 0 ? d - 1 : NAME_NCH + d;
    const char ch = c_name_ch(at);
    if (!d || !name_put(ch))
        return;
    C.nm_strip = 1;
    if (ch == ' ') say("Space");
    else say("%c", ch);
}
void name_type(char ch)                          /* a pad: its character at the mark, and the mark moves on */
{
    if (!name_put(ch))
        return;
    C.nm_pos++, C.nm_edit = 0, C.nm_strip = 0;
    say("%s", C.nm);
}
void name_delete(void)                           /* Delete: the letter before the mark goes; at the name's start, the one on it */
{
    const int n = (int)strlen(C.nm), at = name_step(C.nm_pos, -1), next = name_step(at, 1);
    if (!n)
        return;
    memmove(C.nm + at, C.nm + next, strlen(C.nm + next) + 1);
    C.nm_pos = (uint8_t)at, C.nm_ok = 0;
    say("%s", C.nm[0] ? C.nm : "No letters");
}
/* Names made up, knob 8: to the right a new one, to the left back through the ones made, the name come in with the
 * first. Two short words of a list each, which is this build's own stand-in until it follows the owner's generator */
void name_made(int d)
{
    static const char *const A[16] = { "DUSK", "PALE", "WILD", "SLOW", "DEEP", "COLD", "NEON", "SOFT", "DARK", "LOST", "GOLD", "BLUE", "HAZY", "WARM", "IRON", "MILK" };
    static const char *const B[16] = { "MOTH", "TIDE", "MOON", "FERN", "GLOW", "DUST", "WAVE", "ECHO", "HAZE", "RAIN", "STAR", "ROOM", "LAKE", "BIRD", "SAND", "WIRE" };
    if (!C.nm_hn)
        snprintf(C.nm_hist[0], sizeof C.nm_hist[0], "%s", C.nm), C.nm_hn = 1, C.nm_hi = 0;
    if (d < 0) {
        if (!C.nm_hi) {
            say("%s, the first", C.nm_hist[0]);
            return;
        }
        C.nm_hi--;
    } else if (C.nm_hi + 1 < C.nm_hn)
        C.nm_hi++;
    else {
        if (C.nm_hn >= 12) {                            /* the list is full: its oldest made-up one goes, never the name come in with */
            memmove(C.nm_hist[1], C.nm_hist[2], sizeof C.nm_hist[0] * 10);
            C.nm_hn = 11;
        }
        if (!C.nm_seed)
            C.nm_seed = C.now | 1u;
        C.nm_seed = C.nm_seed * 1664525u + 1013904223u;
        snprintf(C.nm_hist[C.nm_hn], sizeof C.nm_hist[0], "%s %s", A[(C.nm_seed >> 12) & 15], B[(C.nm_seed >> 20) & 15]);
        C.nm_hi = C.nm_hn++;
    }
    snprintf(C.nm, sizeof C.nm, "%s", C.nm_hist[C.nm_hi]);
    C.nm_pos = (uint8_t)strlen(C.nm), C.nm_edit = 0, C.nm_ok = 0, C.nm_strip = 0;
    say("%s", C.nm);
}
void name_done(void)                             /* the tick, or Capture: the name kept, with no spaces at its end */
{
    int i, n = (int)strlen(C.nm);
    for (i = n; i > 0 && C.nm[i - 1] == ' '; i--)
        C.nm[i - 1] = 0;
    if (!C.nm[0]) {
        toast("NO NAME", "YET");
        say("The name has no letters yet");
        C.nm_pos = 0;
        return;
    }
    if (C.nm_for == NM_MACRO) {                         /* a macro's: a command, as a page's renaming is */
        const int m = C.map_src[ML_MAC] % FD_NMAC;
        C.ov = OV_NONE;
        if (cmdq(FC_MACRO, C.trk, -1, -1, m, 2, 0, 0, C.nm, (int)strlen(C.nm))) {
            char a[12];
            snprintf(a, sizeof a, "MACRO %d", m + 1);
            msg(a, C.nm);
        } else
            refused();
        return;
    }
    if (C.nm_for == NM_CLIP) {                          /* an arranger item's clip (622): a command, as a page's renaming is */
        const int h = C.arr_nmrow < FD_NT ? C.arr_nmrow : FD_NT + (C.arr_nmrow - FD_NT) % 3;
        char was[sizeof C.nm];
        int done = 1;
        C.ov = OV_NONE;
        snprintf(was, sizeof was, "%.11s", m_tclips(&P, h)[C.arr_nmclip % FD_NCA].name);       /* (as it was put here) */
        if (strcmp(was, C.nm)) {                        /* a step of undo, as the page's is; the same name is none (813) */
            keep("RENAME");
            done = cmdq(FC_CLIP_NAME, h, C.arr_nmclip, -1, 0, 0, 0, 0, C.nm, (int)strlen(C.nm));
            g_keep = 0;
        }
        if (done)
            msg("CLIP", C.nm);
        else
            refused();
        return;
    }
    if (C.nm_for == NM_TRACK) {                         /* the chosen track's: a command, as a page's renaming is */
        C.ov = OV_NONE;
        if (cmdq(FC_TRACK_NAME, C.trk, -1, -1, 0, 0, 0, 0, C.nm, (int)strlen(C.nm))) {
            char a[12];
            snprintf(a, sizeof a, "TRACK %d", C.trk + 1);
            msg(a, C.nm);
        } else
            refused();
        return;
    }
    for (i = 0; C.nm[i]; i++)
        C.proj_name[i] = C.nm[i] == ' ' ? '_' : C.nm[i];
    C.proj_name[i] = 0;
    C.proj_ask = C.nm_for;
    C.ov = OV_NONE;
}
void name_side(int d)                            /* Left and Right: between the name and the tick */
{
    C.nm_ok = d > 0, C.nm_edit = 0, C.nm_strip = 0;
    name_say();
}

void rt_set(int row, int on)                     /* a place in the list of ROUTES made or taken away, and said */
{
    const int t = C.trk, u = C.rt_row[row % (FD_NT + 1)];
    const fd_track *k = &P.t[t];
    if (!on == !rt_on(row))
        return;
    if (!cmd(FC_ROUTE, -1, -1, 4 * t + (C.rt_notes ? PT_EV_OUT : PT_AU_OUT), u ? 4 * (u - 1) + (C.rt_notes ? PT_EV_IN : PT_AU_IN) : PT_MASTER, on ? 2 : 0, 0)) {
        refused();
        return;
    }
    if (C.rt_notes)                                     /* (no card: the row itself shows it, as a setting's does) */
        say(on ? "%s's notes also play track %d, %s" : "%s's notes no longer play track %d, %s", k->name, u, P.t[(u - 1) & (FD_NT - 1)].name);
    else if (!u)
        say(on ? "%s goes to the master as well" : "%s no longer goes to the master: it is heard through the tracks it goes into", k->name);
    else if (on)
        say("%s also goes into track %d, %s", k->name, u, P.t[u - 1].name);
    else
        say("%s no longer goes into track %d, %s%s", k->name, u, P.t[u - 1].name, k->outs & ~(1u << t) ? "" : ". It goes to the master");
}
