/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* The control layer (core/ctl_core.c), its part: overlays: lists the wheel walks, and the sound browser.
 * What the parts share is in core/ctl_int.h */
#include "ctl_int.h"
#include "badrec.h"

/* ------------------------------------------------------------------ overlays: lists the wheel walks */
static const char *const SPEECH_NAME[3] = { "OFF", "ON", "JOG" };
const char *const SEQ_NAME[SQ_N] = { "STEP", "LANES", "TUMBLE", "" };
/* the i-th of the sequencers a track can have: a kit's are STEP, LANES, TUMBLE; any other's STEP and TUMBLE */
int seq_at(int i) { return T()->type == TY_KIT ? (i < 0 ? 0 : i > 2 ? 2 : i) : i > 0 ? SQ_TUMBLE : SQ_STEP; }

/* The projects' list (Shift + Step 1, docs/M0-AUDIT.md 92): the open one's name first, then what can be done */
static const char *const PM_NAME[8] = { "SAVE", "SAVE NEXT", "SAVE AS", "RENAME", "NEW", "LOAD", "COPY", "COLOUR" };
/* a name written with the wheel: a place for every letter and figure, the first of them "done" */
static const char NAME_CH[NAME_NCH + 1] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789- ";
char c_name_ch(int k) { return NAME_CH[((k % NAME_NCH) + NAME_NCH) % NAME_NCH]; }
int c_name_at(char ch) { const char *q = ch ? strchr(NAME_CH, ch) : 0; return q ? (int)(q - NAME_CH) : 0; }
/* A name being written has the pads (docs/M0-AUDIT.md 98): A to X on the upper three rows in reading order from the top
 * left, Y, Z and the space along the bottom. Shift held: 1 to 8 on the top row, then 9, 0 and the dash, which with the
 * letters and figures is all a project's folder may be called (store.c), and the space along the whole bottom */
char c_name_key(int pad, int shift)
{
    const int row = pad / 8, col = pad % 8;
    if (pad < 0 || pad > 31)
        return 0;
    if (shift)
        return row == 3 ? (char)('1' + col) : row == 2 ? (col == 0 ? '9' : col == 1 ? '0' : col == 2 ? '-' : 0) : row == 0 ? ' ' : 0;
    return row == 3 ? (char)('A' + col) : row == 2 ? (char)('I' + col) : row == 1 ? (char)('Q' + col) : col == 0 ? 'Y' : col == 1 ? 'Z' : ' ';
}
void proj_show(const char *folder, char *out, int cap)
{
    int i;
    snprintf(out, (size_t)cap, "%s", folder);
    for (i = 0; out[i]; i++)
        out[i] = out[i] == '_' ? ' ' : out[i] >= 'a' && out[i] <= 'z' ? (char)(out[i] - 32) : out[i];
}
/* A device's sheet (6.8), as far as it is built: what can be kept of the device under the wheel, and brought back */
/* (the sheet's own words, 6.8: Load, Save As. Each fits the list's line at its full size) */
static const char *const SH_NAME[SH_N] = { "PAD SOUND", "LOAD", "SAVE AS", "LOAD KIT", "SAVE KIT", "LOAD RACK", "SAVE RACK", "SAVE FX RACK", "MACROS", "RANDOM", "HAND MAP", "MACRO MAP", "COPY", "PASTE", "ADD SOUND", "REMOVE ZONE", "KEEP THIS SOUND", "STATIONS" };
/* Tools (Shift + Step 13, docs/M0-AUDIT.md 89): what has no button and is no edit of a clip, for the chosen pad or sound */
const char *const PT_NAME[PT_N] = { "BAKE", "BAKE NEW", "TRIM", "NORMALIZE" };
static const char *const PF_CURVE[3] = { "SOFT", "LINEAR", "HARD" }, *const PF_SENS[3] = { "LOW", "MEDIUM", "HIGH" };
int c_padfn_pack(void) { return (C.pf_fixed & 1) | (C.pf_level & 127) << 1 | (C.pf_curve & 3) << 8 | (C.pf_sens & 3) << 10; }
void c_padfn_set(int v)
{
    C.pf_fixed = v & 1, C.pf_level = (v >> 1 & 127) ? (v >> 1 & 127) : 100, C.pf_curve = (v >> 8 & 3) % 3, C.pf_sens = (v >> 10 & 3) % 3;
}
/* a pad struck that hard, as the settings make it */
int pf_vel(int v)
{
    static const float GAIN[3] = { 0.7f, 1.0f, 1.5f }, BEND[3] = { 0.6f, 1.0f, 1.8f };
    float x;
    if (C.pf_fixed)
        return C.pf_level < 1 ? 1 : C.pf_level;
    if (C.pf_sens == 1 && C.pf_curve == 1)
        return v;
    x = (float)v / 127.0f * GAIN[C.pf_sens % 3];
    x = powf(x > 1 ? 1 : x, BEND[C.pf_curve % 3]);
    v = (int)lroundf(x * 127.0f);
    return v < 1 ? 1 : v > 127 ? 127 : v;
}
void padfn_say(int row)
{
    if (row == 0) say(C.pf_fixed ? "Velocity: fixed, at %d" : "Velocity: as played", C.pf_level);
    else if (row == 1) say("Fixed velocity: %d", C.pf_level);
    else if (row == 2) say("Velocity curve: %s", C.pf_curve == 0 ? "soft" : C.pf_curve == 2 ? "hard" : "linear");
    else say("Pad sensitivity: %s", C.pf_sens == 0 ? "low" : C.pf_sens == 2 ? "high" : "medium");
}
int g_baking;                                    /* a bake asked for here is under way: one more than its pad */
int c_lay_at(int row) { return C.lay_row[row < 0 ? 0 : row > 5 ? 5 : row]; }

/* what one of the Move's kits is called here, from its row ("Electronic/BADSISTA Kit 1.json": BADSISTA 1) */
static void movekit_name(const char *rel, char *out, int cap)
{
    const char *cut = strrchr(rel, '/'), *b = cut ? cut + 1 : rel, *dot = strrchr(b, '.');
    const int len = dot ? (int)(dot - b) : (int)strlen(b);
    int i, k = 0;
    for (i = 0; i < len && k < cap - 1; i++) {
        if (!strncasecmp(b + i, " Kit", 4) && (i + 4 == len || b[i + 4] == ' ')) {
            i += 3;
            continue;
        }
        out[k++] = (char)toupper((unsigned char)b[i]);
    }
    out[k] = 0;
}
/* what can be done with a MIDI effect (Shift and a press of the wheel on it): rows, then the one each row does */
/* a modulator's own list (Shift and a press of the wheel on it, docs/DEVICES-PLAN.md 1.2.2) */
const char *mod_name(int slot)                   /* "LFO 1": a modulator by its kind and its slot */
{
    static char b[16];
    snprintf(b, sizeof b, "%s %d", FD_MOD_NAME[P.t[C.trk].mod[slot & (FD_NMOD - 1)] % MO_N], (slot & (FD_NMOD - 1)) + 1);
    return b;
}
/* MAPPINGS' rows, worked out again from the track as it is now (a page or an undo may have changed its mappings) */
static int mm_build(void)
{
    const fd_track *k = T();
    const int src = C.fx_at & (FD_NMOD - 1);
    int i, n = 0;
    for (i = 0; i < k->nmap; i++)
        if (k->map[i].layer == ML_MOD && k->map[i].src == src)
            C.mm_row[n++] = (uint8_t)i;
    C.ov_n = n;
    C.ov_sel = n ? clampi(C.ov_sel, 0, n - 1) : 0;
    return n;
}
const fd_map *mm_at(int row)                     /* MAPPINGS' row: its mapping as it is now; 0 if there is none there now */
{
    return row >= 0 && row < mm_build() ? &T()->map[C.mm_row[row]] : 0;
}
/* a mapping's value by its device and its name: "FILTER CUTOFF"; sp: for the voice */
void map_where(int t, const fd_map *m, char *out, int cap, char *sp, int scap)
{
    fd_inst in;
    const fd_param *q;
    if (!r_find(&P, t, m->inst, &in) || !in.ty || !(q = dev_param(in.ty->dev, m->param))) {
        snprintf(out, (size_t)cap, "GONE"), snprintf(sp, (size_t)scap, "a value no longer there");
        return;
    }
    if (in.role == RL_PAD || in.role == RL_STRIP || in.role == RL_LAY) {      /* a pad's: which pad */
        snprintf(out, (size_t)cap, "PAD%d %.8s", (in.at % FD_NPAD) + 1, q->label);
        snprintf(sp, (size_t)scap, "Pad %d, %s", (in.at % FD_NPAD) + 1, q->name);
    } else if (in.role == RL_MOD || in.role == RL_INS || in.role == RL_MFX) {   /* a modulator's, an effect's: which, by its place */
        snprintf(out, (size_t)cap, "%.5s%d %.8s", in.ty->dev->name, in.at + 1, q->label);
        snprintf(sp, (size_t)scap, "%s %d, %s", in.ty->dev->say, in.at + 1, q->name);
    } else {
        snprintf(out, (size_t)cap, "%.6s %.8s", in.ty->dev->name, q->label);
        snprintf(sp, (size_t)scap, "%s, %s", in.ty->dev->say, q->name);
    }
}
static int mfxopt_n(void) { return T()->mfx[C.fx_at & (FD_NMFX - 1)] == MZ_MONITOR ? MO_CLEAR + 1 : MO_CLEAR; }      /* a MONITOR's list has CLEAR as well */
static const char *mfxopt_name(int i)
{
    switch (i) {
    case MO_REPLACE: return "REPLACE";
    case MO_POWER: return c_dev_off(C.trk, DV_MFX1 + (C.fx_at & (FD_NMFX - 1))) ? "TURN ON" : "TURN OFF";
    case MO_REMOVE: return "REMOVE";
    case MO_LOADP: return SH_NAME[SH_LOADP];
    case MO_SAVEP: return SH_NAME[SH_SAVEP];
    case MO_COPY: return SH_NAME[SH_COPY];
    case MO_PASTE: return SH_NAME[SH_PASTE];
    case MO_MACMAP: return SH_NAME[SH_MAC];
    case MO_RND: return SH_NAME[SH_RND];
    case MO_EXP: return SH_NAME[SH_EXP];
    case MO_MACROS: return SH_NAME[SH_MACROS];
    default: return "CLEAR";
    }
}
/* QUARTET's PATCH (docs/DEVICES-PLAN.md 5.2): its sixteen cables as a list, knob 1 the chosen one's depth; a press
 * opens its FROM, then its TO, each a list of the points grouped by module. C.ov_edit is which: 0 the cables, 1 FROM,
 * 2 TO; C.fx_at the cable */
int pt_get(int id) { return (int)lroundf(T()->synth[id]); }
int pt_plugged(int k) { return pt_get(QT_C0 + 3 * k) > 0 && pt_get(QT_C0 + 3 * k + 1) > 0; }
int pt_depth(int k) { return (int)lroundf((T()->synth[QT_C0 + 3 * k + 2] * 2 - 1) * 100); }
void pt_stage(int st, int sel)
{
    C.ov_edit = st;
    C.ov_n = st == 0 ? QT_NCABLE : st == 1 ? QO_N : QI_N - 1;
    C.ov_sel = clampi(sel, 0, C.ov_n - 1);
    C.br.moved = C.now, C.br.dir = 0;
}
void pt_say_cable(int k)
{
    const int s = pt_get(QT_C0 + 3 * k) % QO_N, d = pt_get(QT_C0 + 3 * k + 1) % QI_N;
    if (!pt_plugged(k))
        say("Cable %d, not plugged in. A press chooses where it comes from", k + 1);
    else
        say("Cable %d, %s to %s, %d percent", k + 1, QT_OUT_SAY[s], QT_IN_SAY[d], pt_depth(k));
}
void c_ov_item(int i, char *out, int cap)
{
    const char *b;
    if (C.ov == OV_ARRI) {                              /* an arranger item's list (622) */
        arri_list_item(i, out, cap);
        return;
    }
    switch (C.ov) {
    case OV_SETUP:
        if (i == ST_SPEECH) snprintf(out, (size_t)cap, "SPEECH %s", SPEECH_NAME[P.speech % 3]);
        else if (i == ST_BATTERY) {
            if (fd_battery() < 0) snprintf(out, (size_t)cap, "BATTERY -");
            else snprintf(out, (size_t)cap, "BATTERY %d%%", fd_battery());
        }
        else if (i == ST_METRO) snprintf(out, (size_t)cap, "METRO %s", METRO_NAME[C.set_metro % 3]);
        else if (i == ST_RECQ) snprintf(out, (size_t)cap, "REC QUANT %s", C.set_recq ? "ON" : "OFF");
        else if (i == ST_GRAB) snprintf(out, (size_t)cap, "GRAB %s", GRAB_NAME[C.set_grab & 3]);
        else if (i == ST_COUNT) snprintf(out, (size_t)cap, "COUNT IN %s", COUNT_NAME[C.set_count % 3]);
        else if (i == ST_CLOCK) snprintf(out, (size_t)cap, "CLOCK OUT %s", C.set_clock ? "ON" : "OFF");
        else if (i == ST_FM1) snprintf(out, (size_t)cap, "FM-1 %s", C.set_fm1 ? "ON" : "OFF");
        else if (i == ST_WHEEL) snprintf(out, (size_t)cap, "WHEEL %s", C.set_wheel ? "ALL DEVICES" : "ONE DEVICE");
        else if (i == ST_PAGE) snprintf(out, (size_t)cap, "PAGE");
        else if (i == ST_REPORT) snprintf(out, (size_t)cap, "SAVE REPORT");
        else if (i == ST_ABOUT) snprintf(out, (size_t)cap, "VERSION %s", fd_version());
        else if (i == ST_BETA) snprintf(out, (size_t)cap, "BETA %s", fd_beta()[0] ? fd_beta() : "NONE");
        else if (i == ST_SOUND) {
            const int h = fd_sound_held();
            if (h == 1) snprintf(out, (size_t)cap, "SOUND OUT TEST %d%%", fd_host_test_vol ? fd_host_test_vol() : 0);
            else snprintf(out, (size_t)cap, h == 2 ? "SOUND OUT BROWSER" : "SOUND OUT MOVE");
        }
        else snprintf(out, (size_t)cap, "EXIT");
        break;
    case OV_RECM:
        if (i == RM_KNOBS) snprintf(out, (size_t)cap, "KNOBS %s", P.rlanes ? "LANES" : "CLIPS");
        else if (i == RM_SONG) snprintf(out, (size_t)cap, "SONG %s", C.set_song ? "WRITE" : "OFF");
        else if (i == RM_QUANT) snprintf(out, (size_t)cap, "REC QUANT %s", C.set_recq ? "ON" : "OFF");
        else if (i == RM_TRACKS) {
            if (c_on_session()) snprintf(out, (size_t)cap, "TRACKS %d SESSION", c_on_session());
            else snprintf(out, (size_t)cap, "TRACKS ARRANGE");
        }
        else snprintf(out, (size_t)cap, "COUNT IN %s", COUNT_NAME[C.set_count % 3]);
        break;
    case OV_MACRO:
        if (i == 0) snprintf(out, (size_t)cap, "NAME");
        else snprintf(out, (size_t)cap, "COUNT %d", T()->nmac);
        break;
    case OV_TRACK:
        if (C.trow[i % 12] == TR_COLOUR) snprintf(out, (size_t)cap, "COLOUR %s", FD_TRACK_COLNAME[m_track_colour(C.trk)]);     /* (549) */
        else snprintf(out, (size_t)cap, "%s", TR_ROW[C.trow[i % 12] % TR_N]);
        break;
    case OV_TRKTO: snprintf(out, (size_t)cap, "%d %.9s", trkto_at(i) + 1, P.t[trkto_at(i) & (FD_NT - 1)].name); break;
    case OV_ROUTE: {
        const int u = C.rt_row[i % (FD_NT + 1)];
        if (u) snprintf(out, (size_t)cap, "%d %.9s %s", u, P.t[(u - 1) & (FD_NT - 1)].name, rt_on(i) ? "ON" : "OFF");
        else snprintf(out, (size_t)cap, "MASTER %s", rt_on(i) ? "ON" : "OFF");
        break;
    }
    case OV_LAYOUT: snprintf(out, (size_t)cap, "%s", dev_param(dev_of(C.trk, DV_PADS), PD_LAYOUT)->choices[c_lay_at(i)]); break;
    case OV_ENGINE: snprintf(out, (size_t)cap, "%s", dev_engine(C.fx_kind[i % 48])->name); break;
    case OV_ADDI: snprintf(out, (size_t)cap, "%s", addi_name(C.fx_kind[i % 48])); break;
    case OV_PTOOLS: snprintf(out, (size_t)cap, "%s", PT_NAME[C.ptool[i % 6] % PT_N]); break;
    case OV_PADFN:
        if (i == 0) snprintf(out, (size_t)cap, "%s", C.pf_fixed ? "VEL FIXED" : "VEL PLAYED");
        else if (i == 1) snprintf(out, (size_t)cap, "FIXED %d", C.pf_level);
        else if (i == 2) snprintf(out, (size_t)cap, "CURVE %s", PF_CURVE[C.pf_curve % 3]);
        else snprintf(out, (size_t)cap, "SENS %s", PF_SENS[C.pf_sens % 3]);
        break;
    case OV_PMENU:                                      /* the open project's name, then what can be done with it */
        if (i == 0) proj_show(st_project_name(), out, cap);
        else if (i == 8) snprintf(out, (size_t)cap, "COLOUR %s", FD_PROJ_COL[P.col & 15]);
        else snprintf(out, (size_t)cap, "%s", PM_NAME[(i - 1) % 8]);
        break;
    case OV_NAME: snprintf(out, (size_t)cap, "%s", C.nm); break;
    case OV_PROJ:                                       /* the projects by their folders' names, a space where the folder has an underscore; then what makes one */
        if (i < C.nbrowse) proj_show(C.browse[i % NBROWSE], out, cap);
        else snprintf(out, (size_t)cap, "%s", i == C.nbrowse ? "NEW" : "SAVE COPY");
        break;
    case OV_TYPE: snprintf(out, (size_t)cap, "%s", FD_TYPE_NAME[i % TY_N]); break;
    case OV_FX: snprintf(out, (size_t)cap, "%s", dev_insert(C.fx_kind[i % 48])->name); break;
    case OV_MFX: snprintf(out, (size_t)cap, "%s", dev_mfx(C.fx_kind[i % 48])->name); break;
    case OV_MFXOPT: snprintf(out, (size_t)cap, "%s", mfxopt_name(i)); break;
    case OV_MOD: snprintf(out, (size_t)cap, "%s", FD_MOD_NAME[C.fx_kind[i % 48] % MO_N]); break;
    case OV_MODOPT: {
        static const char *const W[MD_N] = { "MAP", "MAPPINGS", "REPLACE", "", "REMOVE", "COPY", "PASTE" };
        snprintf(out, (size_t)cap, "%s", i == MD_POWER ? (c_dev_off(C.trk, DV_MOD1 + (C.fx_at & (FD_NMOD - 1))) ? "SWITCH ON" : "SWITCH OFF") : W[i % MD_N]);
        break;
    }
    case OV_PATCH:
        if (C.ov_edit == 1) snprintf(out, (size_t)cap, "%s", i ? QT_OUT_NAME[i % QO_N] : "PULL OUT");
        else if (C.ov_edit == 2) snprintf(out, (size_t)cap, "%s", QT_IN_NAME[(i + 1) % QI_N]);
        else if (pt_plugged(i)) snprintf(out, (size_t)cap, "%d %s>%s", i + 1, QT_OUT_NAME[pt_get(QT_C0 + 3 * i) % QO_N], QT_IN_NAME[pt_get(QT_C0 + 3 * i + 1) % QI_N]);
        else snprintf(out, (size_t)cap, "%d -", i + 1);
        break;
    case OV_WTAB: snprintf(out, (size_t)cap, "%s", WV_TAB_NAME[i % WV_NTAB]); break;
    case OV_MODMAP: {
        const fd_map *m = mm_at(i);
        char w[24], sp[64];
        if (!m) { snprintf(out, (size_t)cap, "-"); break; }
        map_where(C.trk, m, w, sizeof w, sp, sizeof sp);
        snprintf(out, (size_t)cap, "%s %+d%%", w, (int)lroundf(m->a * 100.0f));
        break;
    }
    case OV_FXOPT:
        if (i >= 9 && i < fxopt_n())
            e8sw_text(i, out, cap);
        else
            snprintf(out, (size_t)cap, "%s", i == 0 ? "REPLACE" : i == 2 ? "REMOVE" : i == 3 ? SH_NAME[SH_LOADP] : i == 4 ? SH_NAME[SH_SAVEP] : i >= fxopt_n() ? SH_NAME[SH_COPY + (i - fxopt_n() > 0)] : i == 8 ? SH_NAME[SH_MACROS] : i >= 5 ? SH_NAME[SH_RND + i - 5] : (C.fx_sx ? m_sx_off(&P, C.fx_sx - 1, C.fx_at) : c_dev_off(C.trk, DV_OF_SLOT(C.fx_at))) ? "TURN ON" : "TURN OFF");
        break;
    case OV_RET: snprintf(out, (size_t)cap, "%s", i < 3 ? RET_NAME[i < 0 ? 0 : i] : dev_insert(C.fx_kind[(i - 3) % 48])->name); break;
    case OV_SEQ: snprintf(out, (size_t)cap, "%s", SEQ_NAME[seq_at(i)]); break;
    case OV_SRC: snprintf(out, (size_t)cap, "%s", i ? m_drum_preset_name(i - 1) : "SAMPLE"); break;
    case OV_SHEET: snprintf(out, (size_t)cap, "%s", SH_NAME[C.sheet[i % 16] % SH_N]); break;
    case OV_STN: snprintf(out, (size_t)cap, "%s", rx_list_name(i)); break;
    case OV_LIB:
        if (C.lib_kit == 1 && i >= C.lib_mine) movekit_name(C.browse[i % NBROWSE], out, cap);
        else if (C.lib_kit == 2 && C.lib_fxat > 0 && i >= C.lib_fxat) snprintf(out, (size_t)cap, "FX: %s", C.browse[i % NBROWSE]);     /* an effects rack among the track's racks (281) */
        else if (C.lib_kit == 2 && C.lib_fxat == 0) snprintf(out, (size_t)cap, "%s", C.browse[i % NBROWSE]);
        else if (C.lib_kit == 2 && i >= C.lib_mine) snprintf(out, (size_t)cap, "%s: %s", T()->type == TY_SYNTH ? "KIT" : "SYNTH", C.browse[i % NBROWSE]);
        else snprintf(out, (size_t)cap, "%s", C.browse[i % NBROWSE]);
        break;
    case OV_TOOLS: c_tool_text(c_tool_at(i), out, cap); break;
    case OV_BROWSE:                                     /* a row: a sound's name is its file's, without the ending */
        (void)b;
        snprintf(out, (size_t)cap, "%s", C.browse[i % NBROWSE]);
        if (C.br.kind[i % NBROWSE] == BR_SOUND && C.br.place > 0 && strrchr(out, '.'))
            *strrchr(out, '.') = 0;
        break;
    default: out[0] = 0; break;
    }
}

/* A row that is a setting: its name and its value apart, for a line that shows both at once (docs/M0-AUDIT.md 91) */
/* row i of the open list is a track's COLOUR (549); its colour in small letters, for the voice; its colour set, n on from what it has
 * (a knob: to the list's ends; wrap, the wheel's click: round), said. A run of turns is one step of undo (cmd's FD_CF_CONT, 548) */
int c_trow_colour(int i) { return C.ov == OV_TRACK && !C.trow_sx && i >= 0 && i < C.ov_n && C.trow[i % 12] == TR_COLOUR; }
const char *c_track_colour_said(int t, char *out, int cap)
{
    int i;
    snprintf(out, (size_t)cap, "%s", FD_TRACK_COLNAME[m_track_colour(t)]);
    for (i = 0; out[i]; i++)
        out[i] = (char)tolower((unsigned char)out[i]);
    return out;
}
void trow_colour_turn(int n, int wrap)
{
    const int t = C.trk, was = m_track_colour(t), to = wrap ? (was + n + FD_NTCOL) % FD_NTCOL : clampi(was + n, 0, FD_NTCOL - 1);
    char cn[16];
    if (to == was)
        return;
    if (!C.col_run)                                     /* (the changes of one visit to the list are one step of undo, 549; the next visit's another, 599) */
        keep("TRACK COLOUR");
    if (clipx(FC_TRACK_COLOUR, t, -1, to, 0, 0, 0)) {
        C.col_run = 1;
        say("Track %d is now %s", t + 1, c_track_colour_said(t, cn, sizeof cn));
    }
}
int c_ov_split(int i, char *lab, int lcap, char *val, int vcap)
{
    if (C.ov == OV_PADFN) {
        static const char *const L[4] = { "VEL", "LEVEL", "CURVE", "SENS" };
        snprintf(lab, (size_t)lcap, "%s", L[i & 3]);
        if (i == 0) snprintf(val, (size_t)vcap, "%s", C.pf_fixed ? "FIXED" : "PLAYED");
        else if (i == 1) snprintf(val, (size_t)vcap, "%d", C.pf_level);
        else if (i == 2) snprintf(val, (size_t)vcap, "%s", PF_CURVE[C.pf_curve % 3]);
        else snprintf(val, (size_t)vcap, "%s", PF_SENS[C.pf_sens % 3]);
        return 1;
    }
    if (C.ov == OV_ARRI && arri_list_time(i)) {         /* the arranger's TIME (623) */
        snprintf(lab, (size_t)lcap, "TIME"), snprintf(val, (size_t)vcap, "%s", P.tsec ? "SEC" : "BEATS");
        return 1;
    }
    if (C.ov == OV_RECM) {                              /* as the settings' rows: the name small, the value large (docs/BETA19-SPEC.md 6) */
        static const char *const L[RM_N] = { "KNOBS", "SONG", "REC QUANT", "COUNT IN", "TRACKS" };     /* (KNOBS, so its value is large: answer 13) */
        snprintf(lab, (size_t)lcap, "%s", L[i >= 0 && i < RM_N ? i : 0]);
        if (i == RM_TRACKS && c_on_session())
            snprintf(val, (size_t)vcap, "%d SESSION", c_on_session());
        else
            snprintf(val, (size_t)vcap, "%s", i == RM_TRACKS ? "ARRANGE" : i == RM_SONG ? (C.set_song ? "WRITE" : "OFF") : i == RM_KNOBS ? (P.rlanes ? "LANES" : "CLIPS") : i == RM_QUANT ? (C.set_recq ? "ON" : "OFF") : COUNT_NAME[C.set_count % 3]);
        return 1;
    }
    if (C.ov == OV_SETUP && !setup_do(i)) {
        static const char *const L[ST_PAGE] = { "SPEECH", "BATTERY", "SOUND OUT", "METRO", "REC QUANT", "GRAB", "COUNT IN", "CLOCK OUT", "FM-1", "WHEEL" };
        snprintf(lab, (size_t)lcap, "%s", L[i < ST_PAGE ? i : 0]);
        if (i == ST_BATTERY) {                          /* a reading, but one looked for: its value large (713) */
            const int b = fd_battery();
            if (b < 0) snprintf(val, (size_t)vcap, "-");
            else snprintf(val, (size_t)vcap, "%d%%", b);
            return 1;
        }
        if (i == ST_SOUND) {
            const int h = fd_sound_held();
            if (h == 1) snprintf(val, (size_t)vcap, "TEST %d%%", fd_host_test_vol ? fd_host_test_vol() : 0);
            else snprintf(val, (size_t)vcap, "%s", h == 2 ? "BROWSER" : "MOVE");
            return 1;
        }
        snprintf(val, (size_t)vcap, "%s", i == ST_COUNT ? COUNT_NAME[C.set_count % 3] : i == ST_CLOCK ? (C.set_clock ? "ON" : "OFF") : i == ST_FM1 ? (C.set_fm1 ? "ON" : "OFF") : i == ST_WHEEL ? (C.set_wheel ? "ALL DEVICES" : "ONE DEVICE") : i == ST_SPEECH ? SPEECH_NAME[P.speech % 3] : i == ST_METRO ? METRO_NAME[C.set_metro % 3] : i == ST_RECQ ? (C.set_recq ? "ON" : "OFF") : GRAB_NAME[C.set_grab & 3]);
        return 1;
    }
    if (C.ov == OV_SETUP) {                             /* 2: a reading, its value small; or what a press does, its name alone (docs/mockups/move-screen 4) */
        val[0] = 0;
        if (i == ST_ABOUT) snprintf(lab, (size_t)lcap, "VERSION"), snprintf(val, (size_t)vcap, "%s", fd_version());
        else if (i == ST_BETA) snprintf(lab, (size_t)lcap, "BETA"), snprintf(val, (size_t)vcap, "%s", fd_beta()[0] ? fd_beta() : "NONE");
        else c_ov_item(i, lab, lcap);
        return 2;
    }
    if (C.ov == OV_MACRO && i == 1) {
        snprintf(lab, (size_t)lcap, "COUNT"), snprintf(val, (size_t)vcap, "%d", T()->nmac);
        return 1;
    }
    if (C.ov == OV_PATCH) {                             /* a cable: where from and to small, its depth large; a point: its module small, its name large */
        if (C.ov_edit == 1) {
            snprintf(lab, (size_t)lcap, "%s", i ? QT_MOD_NAME[QT_OUT_MOD[i % QO_N] % 13] : "CABLE");
            snprintf(val, (size_t)vcap, "%s", i ? QT_OUT_NAME[i % QO_N] : "PULL OUT");
        } else if (C.ov_edit == 2) {
            snprintf(lab, (size_t)lcap, "%s", QT_MOD_NAME[QT_IN_MOD[(i + 1) % QI_N] % 13]);
            snprintf(val, (size_t)vcap, "%s", QT_IN_NAME[(i + 1) % QI_N]);
        } else if (pt_plugged(i)) {
            snprintf(lab, (size_t)lcap, "%d %s>%s", i + 1, QT_OUT_NAME[pt_get(QT_C0 + 3 * i) % QO_N], QT_IN_NAME[pt_get(QT_C0 + 3 * i + 1) % QI_N]);
            snprintf(val, (size_t)vcap, "%+d%%", pt_depth(i));
        } else
            snprintf(lab, (size_t)lcap, "CABLE %d", i + 1), snprintf(val, (size_t)vcap, "-");
        return 1;
    }
    if (C.ov == OV_MODMAP) {                            /* a value it moves: its name small, how far large */
        const fd_map *m = mm_at(i);
        char sp[64];
        if (!m) return 0;
        map_where(C.trk, m, lab, lcap, sp, sizeof sp);
        if (m->flags & MF_OFF) snprintf(val, (size_t)vcap, "OFF");
        else snprintf(val, (size_t)vcap, "%+d%%", (int)lroundf(m->a * 100.0f));
        return 1;
    }
    if (C.ov == OV_ROUTE) {
        const int u = C.rt_row[i % (FD_NT + 1)];
        if (u) snprintf(lab, (size_t)lcap, "%d %.9s", u, P.t[(u - 1) & (FD_NT - 1)].name);
        else snprintf(lab, (size_t)lcap, "MASTER");
        snprintf(val, (size_t)vcap, "%s", rt_on(i) ? "ON" : "OFF");
        return 1;
    }
    if (c_trow_colour(i)) {                             /* the track's colour (549) */
        snprintf(lab, (size_t)lcap, "COLOUR"), snprintf(val, (size_t)vcap, "%s", FD_TRACK_COLNAME[m_track_colour(C.trk)]);
        return 1;
    }
    if (C.ov == OV_PMENU && i == 8) {
        snprintf(lab, (size_t)lcap, "COLOUR"), snprintf(val, (size_t)vcap, "%s", FD_PROJ_COL[P.col & 15]);
        return 1;
    }
    return 0;
}
/* Knob 1 in a list is the chosen row's value, where the row has one: 1, and how far along it is, for its light */
int c_ov_knob(float *v)
{
    float x = 1;
    int has = 0;
    if (C.ov == OV_PADFN)
        has = 1, x = C.ov_sel == 0 ? (float)C.pf_fixed : C.ov_sel == 1 ? (float)C.pf_level / 127.0f : (float)(C.ov_sel == 2 ? C.pf_curve : C.pf_sens) / 2.0f;
    else if (C.ov == OV_SETUP && setup_n(C.ov_sel))
        has = 1, x = (float)setup_get(C.ov_sel) / (float)(setup_n(C.ov_sel) - 1);
    else if (C.ov == OV_RECM)
        has = 1, x = (float)recm_get(C.ov_sel) / (float)(recm_n(C.ov_sel) - 1);
    else if (c_trow_colour(C.ov_sel))
        has = 1, x = (float)m_track_colour(C.trk) / (float)(FD_NTCOL - 1);
    else if (C.ov == OV_PMENU && C.ov_sel == 8)
        has = 1, x = (float)(P.col & 15) / 15.0f;
    else if (C.ov == OV_MACRO && C.ov_sel == 1)
        has = 1, x = (float)(T()->nmac - 2) / 14.0f;
    else if (C.ov == OV_TOOLS)
        has = c_tool_has_amount(c_tool_at(C.ov_sel));
    else if (C.ov == OV_ROUTE)
        has = 1, x = (float)rt_on(C.ov_sel);
    else if (C.ov == OV_MODMAP && mm_at(C.ov_sel))
        has = 1, x = (mm_at(C.ov_sel)->a + 1.0f) / 2.0f;
    else if (C.ov == OV_PATCH && !C.ov_edit && pt_plugged(C.ov_sel))
        has = 1, x = T()->synth[QT_C0 + 3 * C.ov_sel + 2];
    if (v) *v = x;
    return has;
}

const char *c_ov_title(void)
{
    if (C.ov == OV_PAGES)
        return "PAGES";
    if (C.ov == OV_RECM)
        return "RECORD";
    if (C.ov == OV_ARRI)
        return C.ai_item ? "ITEM" : "ARRANGER";
    if (C.ov == OV_NAME && C.nm_for == NM_CLIP)
        return "CLIP NAME";
    static const char *const N[] = { "", "SETTINGS", "TEMPO", "SAMPLE", "TRACK TYPE", "EFFECT", "", "", "SEQUENCER", "CLIP TOOLS", "PAD SOUND", "", "", "PROJECTS", "PAD LAYOUT", "INSTRUMENT", "TOOLS", "PAD FUNCTIONS", "PROJECT", "NAME", "ADD DEVICE", "TRACK", "COPY TO" };
    static char tb[20];
    if (C.ov == OV_TRACK) {
        if (C.trow_sx)                                  /* a return's or the master's own list (281) */
            return SP_NAME[6 + (C.trow_sx - 1) % 3];
        snprintf(tb, sizeof tb, "TRACK %d", C.trk + 1);
        return tb;
    }
    if (C.ov == OV_TRKTO && C.trkto_for)
        return "SLICE ONTO";
    if (C.ov == OV_MACRO)
        return "MACROS";
    if (C.ov == OV_ROUTE)
        return C.rt_notes ? "NOTES PLAY" : "SOUND GOES TO";
    if (C.ov == OV_BROWSE && C.br.multi)
        return "INSTRUMENT";
    if (C.ov == OV_NAME && C.nm_for == NM_MACRO)
        return "MACRO NAME";
    if (C.ov == OV_NAME && C.nm_for == NM_TRACK)
        return "TRACK NAME";
    if (C.ov == OV_STN) {                               /* BAD RECEPTION's station it is about (808) */
        snprintf(tb, sizeof tb, "%d %.12s", (C.rx_stn & 7) + 1, c_rx_station(C.trk, C.rx_stn));
        return tb;
    }
    if (C.ov == OV_SHEET)                               /* the device's own name over what can be done with it */
        return c_dev(C.trk)->name;
    if (C.ov == OV_LIB)
        return C.lib_kit == 2 ? "RACKS" : C.lib_kit ? "KITS" : "PRESETS";
    if (C.ov == OV_FXOPT)                               /* the effect's own name over what can be done with it */
        return dev_insert(fxo_kind())->name;
    if (C.ov == OV_MFXOPT)
        return dev_mfx(T()->mfx[C.fx_at & (FD_NMFX - 1)])->name;
    if (C.ov == OV_MFX)
        return "MIDI EFFECT";
    if (C.ov == OV_MOD)
        return "MODULATOR";
    if (C.ov == OV_MODOPT)
        return mod_name(C.fx_at);
    if (C.ov == OV_MODMAP) {
        snprintf(tb, sizeof tb, "%s MOVES", mod_name(C.fx_at));
        return tb;
    }
    if (C.ov == OV_PATCH) {
        if (C.ov_edit) snprintf(tb, sizeof tb, "CABLE %d %s", C.fx_at + 1, C.ov_edit == 1 ? "FROM" : "TO");
        else snprintf(tb, sizeof tb, "PATCH");
        return tb;
    }
    if (C.ov == OV_RET)
        return SP_NAME[SP_RA + (C.fx_at & 1)];
    if (C.ov == OV_WTAB)
        return C.fx_at ? "TABLE B" : "TABLE A";
    return N[C.ov];
}

/* a pad layout in a sentence: what the hand finds where */
static const char *lay_words(int t, int lay)
{
    if (P.t[t].type == TY_KIT)
        return lay == LK_BOTH ? "All 32 pads: bank 1 on the left, bank 2 on the right"
             : lay == LK_LAYERS ? "16 pads on the left, and the chosen pad's layers on the right"
             : lay == LK_PITCH ? "16 pads on the left, and the chosen pad at 16 pitches on the right, a semitone a pad. Plus and Minus move them an octave"
             : "16 pads on the left, and the chosen pad at 16 strengths on the right";
    return lay == LY_RADIO ? "Eight stations, a column each. From the bottom: kept moments, bits, beat, and tune in. Press tune in harder for better reception"
         : lay == LY_TANKS ? "Eight tanks, a column each. From the bottom: tap, shake, feed and drop. Press tap harder to rub"
         : lay == LY_STRUM ? "Six strings along the bottom, Mute All and Strum All at its ends. Above, chords on the scale: triad, seventh, sus. Last column: open, capo down, up"
         : lay == LY_CHROM ? "Isomorphic, every semitone: a pad a semitone, a row a fourth"
         : lay == LY_KEYS ? "Two keyboards, one over the other: white keys with the black keys above them"
         : lay == LY_OCT4 ? "Four octaves in key: a row an octave of the scale"
         : "Isomorphic, in key: only the notes of the scale";
}
int c_ov_battery(int row) { return C.ov == OV_SETUP && row == ST_BATTERY && fd_battery() >= 0; }
/* What a click on a list's row does: the cursor at its left is drawn from this (docs/M0-AUDIT.md 89) */
int c_ov_cur(int row)
{
    const fd_track *t = T();
    if (row < 0 || row >= C.ov_n)
        return -1;
    switch (C.ov) {
    case OV_BROWSE: return C.br.kind[row] == BR_BACK ? CUR_BACK : C.br.kind[row] == BR_DIR ? CUR_OPEN : CUR_SOUND;
    case OV_SETUP: return setup_read(row) ? CUR_READ : !setup_do(row) ? CUR_CHOICE : CUR_PRESS;
    case OV_PMENU: return row == 0 ? CUR_USE : row == 5 ? CUR_NEW : row == 3 || row == 4 || row == 6 ? CUR_OPEN : row == 8 ? CUR_CHOICE : CUR_DO;
    case OV_TRACK: return C.trow[row % 12] == TR_WIPE || C.trow[row % 12] == TR_REMOVE ? CUR_DO : C.trow[row % 12] == TR_COLOUR ? CUR_CHOICE : CUR_OPEN;
    case OV_TRKTO: return CUR_DO;
    case OV_MACRO: return row ? CUR_CHOICE : CUR_OPEN;
    case OV_PROJ: return row == C.nbrowse ? CUR_NEW : row > C.nbrowse ? CUR_DO : !strcmp(C.browse[row % NBROWSE], st_project_name()) ? CUR_USE : CUR_OPEN;
    case OV_TYPE: return row == t->type ? CUR_USE : CUR_DO;
    case OV_FX: return C.fx_at >= 0 && t->ins[C.fx_at & (FD_NINS - 1)] == C.fx_kind[row % 48] ? CUR_USE : CUR_DO;
    case OV_MFX: return C.fx_at >= 0 && t->mfx[C.fx_at & (FD_NMFX - 1)] == C.fx_kind[row % 48] ? CUR_USE : CUR_DO;
    case OV_MFXOPT: return row == MO_REPLACE || row == MO_LOADP || row == MO_MACMAP || row == MO_RND || row == MO_EXP || row == MO_MACROS ? CUR_OPEN : row == MO_POWER ? CUR_CHOICE : CUR_DO;
    case OV_MOD: return C.fx_at >= 0 && t->mod[C.fx_at & (FD_NMOD - 1)] == C.fx_kind[row % 48] ? CUR_USE : CUR_DO;
    case OV_MODOPT: return row == MD_MAP || row == MD_MAPS || row == MD_REPLACE ? CUR_OPEN : row == MD_POWER ? CUR_CHOICE : CUR_DO;
    case OV_MODMAP: return CUR_CHOICE;
    case OV_PATCH:
        if (C.ov_edit == 1) return row == pt_get(QT_C0 + 3 * C.fx_at) && row ? CUR_USE : CUR_DO;
        if (C.ov_edit == 2) return row + 1 == pt_get(QT_C0 + 3 * C.fx_at + 1) ? CUR_USE : CUR_DO;
        return pt_plugged(row) ? CUR_CHOICE : CUR_OPEN;
    case OV_WTAB: return row == pt_get(WV_TAB + 12 * (C.fx_at & 1)) ? CUR_USE : CUR_DO;
    case OV_FXOPT: return row >= fxopt_n() ? CUR_DO : row >= 9 ? CUR_CHOICE : row == 0 || row == 3 || row >= 5 ? CUR_OPEN : row == 1 ? CUR_CHOICE : CUR_DO;
    case OV_RET: return (row < 3 ? !P.ret_ins[C.fx_at & 1] && P.ret[C.fx_at & 1] % 3 == row : P.ret_ins[C.fx_at & 1] == C.fx_kind[(row - 3) % 48]) ? CUR_USE : CUR_DO;
    case OV_SEQ: return seq_at(row) == t->seq ? CUR_USE : CUR_DO;
    case OV_SRC: {
        const fd_slot *sl = &t->slot[m_cur_slot(t)];
        const int at = sl->src == SRC_DRUM ? 1 + clampi(!strncmp(sl->path, "drum:", 5) ? atoi(sl->path + 5) : 0, 0, m_drum_preset_n() - 1) : 0;
        return row == at ? CUR_USE : CUR_DO;
    }
    case OV_STN: return row == RXL_TRACK ? (rx_kept_len(C.trk, C.rx_stn) ? CUR_DO : CUR_USE) : row == RXL_SCENE ? CUR_DO : CUR_OPEN;
    case OV_SHEET: return C.sheet[row % 16] == SH_ZADD || C.sheet[row % 16] == SH_STN ? CUR_OPEN : C.sheet[row % 16] == SH_SAVEP || C.sheet[row % 16] == SH_SAVEK || C.sheet[row % 16] == SH_SAVEC || C.sheet[row % 16] == SH_SAVEF || C.sheet[row % 16] >= SH_COPY ? CUR_DO : CUR_OPEN;
    case OV_LAYOUT: return c_lay_at(row) == C.lay_was ? CUR_USE : CUR_DO;
    case OV_ENGINE: return C.fx_kind[row % 48] == t->engine ? CUR_USE : CUR_DO;
    case OV_ADDI: return CUR_DO;
    case OV_PADFN: return row == 1 ? CUR_VALUE : CUR_CHOICE;
    case OV_ROUTE: return CUR_CHOICE;
    case OV_RECM: return CUR_CHOICE;
    case OV_ARRI: return arri_list_time(row) ? CUR_CHOICE : arri_list_opens(row) ? CUR_OPEN : CUR_DO;
    default: return CUR_DO;
    }
}
void ov_say(void)
{
    char b[48];
    c_ov_item(C.ov_sel, b, sizeof b);
    if (C.ov == OV_PROJ)                                /* the colour of the project under the wheel, for the pads */
        C.ov_col = C.ov_sel < C.nbrowse ? st_project_colour_kept(C.browse[C.ov_sel % NBROWSE], C.proj_col[C.ov_sel % NBROWSE]) : 0;
    if (C.ov == OV_BROWSE)
        br_say();
    else if (C.ov == OV_LIB && C.lib_kit == 1 && C.ov_sel >= C.lib_mine)
        say("%s, a Move kit", b);
    else if (C.ov == OV_LIB && C.lib_kit == 2 && C.ov_sel >= C.lib_mine && !(C.lib_fxat >= 0 && C.ov_sel >= C.lib_fxat))
        say("%s, a %s's rack. This track is %s", C.browse[C.ov_sel % NBROWSE], T()->type == TY_SYNTH ? "kit" : "synth", T()->type == TY_SYNTH ? "a synth" : "a kit");
    else if (C.ov == OV_LIB && !C.lib_kit && C.lib_tone && C.ov_sel >= C.lib_mine)
        say("%s, a factory sound", b);
    else if (C.ov == OV_LIB && !C.lib_kit && C.lib_fxk && C.ov_sel >= C.lib_mine)
        say("%s, a factory preset", b);                       /* one of the Move's own, after the person's */
    else if (C.ov == OV_PMENU && C.ov_sel == 0)
        say("Project %s", b);
    else if (C.ov == OV_PROJ && C.ov_sel < C.nbrowse && !strcmp(C.browse[C.ov_sel % NBROWSE], st_project_name()))
        say("%s, open", b);                             /* the open one: the cursor is a tick, and the voice says it */
    else if (C.ov == OV_LAYOUT)
        say("%s. %s%s", b, lay_words(C.trk, c_lay_at(C.ov_sel)), m_pad_bend(T()) ? ". The left column bends" : "");
    else if (C.ov == OV_PADFN)
        padfn_say(C.ov_sel);
    else if (C.ov == OV_SETUP)
        setup_say(C.ov_sel);
    else if (C.ov == OV_RECM)
        recm_say(C.ov_sel);
    else if (C.ov == OV_ARRI)
        arri_list_say();
    else if (C.ov == OV_STN)
        rx_list_say();
    else if (C.ov == OV_SHEET && C.sheet[C.ov_sel % 16] == SH_STN)
        say("Stations: what one of its eight plays, its track or a sound that is kept");
    else if (C.ov == OV_PATCH && C.ov_edit == 1)
        say("%s", C.ov_sel ? QT_OUT_SAY[C.ov_sel % QO_N] : "Pull the cable out");
    else if (C.ov == OV_PATCH && C.ov_edit == 2)
        say("%s", QT_IN_SAY[(C.ov_sel + 1) % QI_N]);
    else if (C.ov == OV_PATCH)
        pt_say_cable(C.ov_sel);
    else if (C.ov == OV_WTAB)
    {
        if (C.ov_sel >= WV_NBUILT)
            say(wv_place_holds(C.trk, C.ov_sel - WV_NBUILT) ? "Made from pad sound %d" : "Pad sound %d, which holds nothing yet", C.ov_sel - WV_NBUILT + 1);
        else say("%s", b);
    }
    else if (C.ov == OV_MODMAP && mm_at(C.ov_sel)) {
        const fd_map *m = mm_at(C.ov_sel);
        char w[24], sp[64];
        map_where(C.trk, m, w, sizeof w, sp, sizeof sp);
        if (m->flags & MF_OFF) say("%s, switched off. A press switches it on; Delete and a press takes it away", sp);
        else say("%s, %d percent. Knob 1 sets how far; a press switches it off; Delete and a press takes it away", sp, (int)lroundf(m->a * 100.0f));
    } else if (C.ov == OV_ROUTE) {
        const int u = C.rt_row[C.ov_sel % (FD_NT + 1)];
        if (u) say("Track %d, %s: %s", u, P.t[(u - 1) & (FD_NT - 1)].name, rt_on(C.ov_sel) ? "on" : "off");
        else say("Master: %s", rt_on(C.ov_sel) ? "on" : "off");
    }                            /* (the row is EXIT, to fit; the voice has room for all of it) */
    else if (C.ov == OV_PMENU && C.ov_sel == 8)
        say("Colour: %s", FD_PROJ_COL[P.col & 15]);
    else if (c_trow_colour(C.ov_sel)) {
        char cn[16];
        say("Colour: %s", c_track_colour_said(C.trk, cn, sizeof cn));
    }
    else if (C.ov == OV_PMENU && C.ov_sel == 7)
        say("Copy: a copy of this project is kept beside it");
    else if (C.ov == OV_MACRO && C.ov_sel == 0) {
        char mb[12];
        say("Name: macro %d, %s", (C.map_src[ML_MAC] % FD_NMAC) + 1, m_mac_name(T(), C.map_src[ML_MAC] % FD_NMAC, mb));
    } else if (C.ov == OV_MACRO)
        say("Count: %d macros", T()->nmac);
    else if (C.ov == OV_TRKTO && C.trkto_for) {
        const fd_track *q = &P.t[trkto_at(C.ov_sel) & (FD_NT - 1)];
        say("Track %d, %s%s", trkto_at(C.ov_sel) + 1, q->name, q->type == TY_EMPTY ? ", empty: it becomes a kit" : q->type == TY_KIT ? ", a kit: its first pads are replaced" : ", not a kit");
    } else if (C.ov == OV_TRKTO)
        say("Track %d, %s%s", trkto_at(C.ov_sel) + 1, P.t[trkto_at(C.ov_sel) & (FD_NT - 1)].name, P.t[trkto_at(C.ov_sel) & (FD_NT - 1)].type == TY_EMPTY ? ", empty" : "");
    else if (C.ov == OV_TRACK && C.trow[C.ov_sel % 12] == TR_WIPE)
        say("Clear: every clip of the track emptied");
    else if (C.ov == OV_TRACK && C.trow[C.ov_sel % 12] == TR_REMOVE)
        say("Remove: the track left empty, with no instrument, effects or clips");
    else if (C.ov == OV_TRACK && C.trow_sx && C.trow[C.ov_sel % 12] == TR_LOADR)
        say("Load rack: one of your effects racks in place of %s's effects, macros and modulators", sx_name((C.trow_sx - 1) % 3));
    else if (C.ov == OV_TRACK && C.trow_sx && C.trow[C.ov_sel % 12] == TR_SAVER)
        say("Save rack: %s's effects with its macros and modulators, kept as an effects rack of yours", sx_name((C.trow_sx - 1) % 3));
    else if (C.ov == OV_TRACK && C.trow[C.ov_sel % 12] == TR_LOADR)
        say("Load rack: one of your racks in place of the whole track, its instrument or kit with its effects, MIDI effects, modulators and macros; or an effects rack in place of its effects");
    else if (C.ov == OV_TRACK && C.trow[C.ov_sel % 12] == TR_SAVER)
        say("Save rack: the whole track, its instrument or kit with its effects, MIDI effects, modulators and macros, kept as a rack of yours");
    else if (C.ov == OV_TRACK && C.trow[C.ov_sel % 12] == TR_SAVEFX)
        say("Save effects rack: this track's audio effects with its macros and modulators, kept as an effects rack of yours");
    else if (C.ov == OV_SHEET && C.sheet[C.ov_sel % 16] == SH_SAVEF)
        say("Save effects rack: this track's audio effects with its macros and modulators, kept as an effects rack of yours");
    else if (C.ov == OV_LIB && C.lib_fxat >= 0 && C.ov_sel >= C.lib_fxat)
        say("%s, an effects rack", C.browse[C.ov_sel % NBROWSE]);
    else if (C.ov == OV_SHEET && C.sheet[C.ov_sel % 16] == SH_KEEP)
        say(c_radio(C.trk) ? "Keep this moment: the place on the dial, the universe and every value, on the next free pad of its bottom row" : "Keep this sound: what a step has thrown becomes your own");
    else if (C.ov == OV_SHEET && C.sheet[C.ov_sel % 16] >= SH_ZADD) {    /* ZONES' own */
        char zn[40];
        if (C.sheet[C.ov_sel % 16] == SH_ZADD) say("Add sound: a sound file as a new zone");
        else if (!T()->nzone) say("Remove zone: there are no zones");
        else say("Remove zone: zone %d, %s", T()->zsel + 1, c_zone_name(C.trk, T()->zsel, zn, sizeof zn));
    } else if ((C.ov == OV_SHEET && C.sheet[C.ov_sel % 16] >= SH_COPY && C.sheet[C.ov_sel % 16] <= SH_PASTE) || (C.ov == OV_FXOPT && C.ov_sel >= fxopt_n())) {
        const int paste = C.ov == OV_SHEET ? C.sheet[C.ov_sel % 16] == SH_PASTE : C.ov_sel > fxopt_n();
        if (!paste) say("Copy: this device as it stands, to paste on another track");
        else if (C.dcb) say("Paste: %s, as it was copied", C.dcb_name);
        else say("Paste: nothing is copied yet");
    } else if (C.ov == OV_SHEET && C.sheet[C.ov_sel % 16] >= SH_LOADK && C.sheet[C.ov_sel % 16] <= SH_SAVEC)     /* a kit is the pads; a chain the pads and the track's effects (docs/M0-AUDIT.md 138) */
        say("%s", C.sheet[C.ov_sel % 16] == SH_LOADK ? "Load kit: the pads only. This track's effects stay" : C.sheet[C.ov_sel % 16] == SH_SAVEK ? "Save kit: the pads, without the track's effects"
                  : T()->type == TY_SYNTH ? (C.sheet[C.ov_sel % 16] == SH_LOADC ? "Load rack: an instrument with its devices and macros, in place of this track's" : "Save rack: the instrument with this track's devices and macros")      /* (a synth's, 139; racks, docs/DEVICES-PLAN.md 1.3) */
                  : C.sheet[C.ov_sel % 16] == SH_LOADC ? "Load rack: a kit with its devices and macros, in place of this track's" : "Save rack: the kit with this track's devices and macros");
    else if (C.ov == OV_SHEET && C.sheet[C.ov_sel % 16] >= SH_MACROS)
        say("%s", C.sheet[C.ov_sel % 16] == SH_MACROS ? "Macros: the track's macros on the knobs" : C.sheet[C.ov_sel % 16] == SH_RND ? "Random: the track's random sources, and the values of any device on the track that follow them" : C.sheet[C.ov_sel % 16] == SH_EXP ? "Hand map: the track's, values of any device on the track that follow how hard a note is struck, the pitch wheel, the mod wheel or pressure" : "Macro map: values the track's macros hold");
    else if (c_ov_cur(C.ov_sel) == CUR_USE && C.ov != OV_PROJ)
        say("%s, in use", b);
    else
        say("%s", b);
}

/* ------------------------------------------------------------------ the sound browser (docs/M0-AUDIT.md 62)
 * After RemoteFM1 for Move's: places at the top (the starter sounds, the person's own samples, the Move's library),
 * folders walked one at a time with Back as a folder's first row, three rows on the screen with the chosen one in
 * the middle. A sound is put on the pad as the wheel rests on it, so it is heard as the pad is: by the sequencer
 * while the clock runs, and struck once by the browser itself only while the clock is stopped (the owner's rule: a
 * preview only when playback is stopped). A press keeps it and leaves. The Back button goes up a folder, then to
 * the top, then leaves and gives the pad back what it held, as RemoteFM1 does: the sounds rested on are one step of
 * undo (docs/M0-AUDIT.md 132), and leaving undoes it, so the pad has the very sound it had, trimmed as it was. */
static void br_fill(void)
{
    char tmp[1300];
    int n = 0, i;
    if (C.br.place < 0 && C.br.multi) {                 /* MULTI's: the person's own library, and the Multisampler module's where it is installed */
        if (so_lib_path(0, "", tmp, (int)sizeof tmp))
            snprintf(C.browse[n], 160, "USER LIB"), C.br.kind[n] = BR_DIR, C.br.root[n++] = 1;
        if (so_lib_path(3, "", tmp, (int)sizeof tmp))
            snprintf(C.browse[n], 160, "SFZ LIB"), C.br.kind[n] = BR_DIR, C.br.root[n++] = 4;
    } else if (C.br.place < 0) {                        /* the top: the places this host has */
        snprintf(C.browse[n], 160, "STARTER"), C.br.kind[n] = BR_DIR, C.br.root[n++] = 0;      /* (names of nine letters or fewer: a row not chosen shows no more) */
        if (so_lib_path(0, "", tmp, (int)sizeof tmp))
            snprintf(C.browse[n], 160, "USER LIB"), C.br.kind[n] = BR_DIR, C.br.root[n++] = 1;
        if (so_lib_path(1, "", tmp, (int)sizeof tmp))
            snprintf(C.browse[n], 160, "MOVE LIB"), C.br.kind[n] = BR_DIR, C.br.root[n++] = 2;
    } else {
        snprintf(C.browse[n], 160, "BACK"), C.br.kind[n++] = BR_BACK;
        if (C.br.place == 0)
            for (i = 0; i < FD_NBUILTIN - c_radio(C.br.t) && n < NBROWSE; i++)      /* (for a radio's station the last is no sound: it stands for none, 808) */
                snprintf(C.browse[n], 160, "%s", FD_BUILTIN_NAME[i]), C.br.kind[n++] = BR_SOUND;
        else
            n += so_lib_dir2(C.br.place - 1, C.br.rel, C.browse + n, C.br.kind + n, NBROWSE - n, C.br.multi);
    }
    C.nbrowse = C.ov_n = n;
    C.ov_sel = clampi(C.ov_sel, 0, n - 1);
    C.br.loaded = -1, C.br.land = 0, C.br.moved = C.now, C.br.dir = 0;
}
/* what a row's sound is called by the project: a starter sound, or a file's path on this host. 0: none */
int br_path(int row, char *out, int cap)
{
    char rel[600];
    if (row < 0 || row >= C.ov_n || C.br.kind[row] != BR_SOUND)
        return 0;
    if (C.br.place == 0)
        return snprintf(out, (size_t)cap, "builtin:%d", row - 1) > 0;
    snprintf(rel, sizeof rel, "%s%s%s", C.br.rel, C.br.rel[0] ? "/" : "", C.browse[row]);
    return so_lib_path(C.br.place - 1, rel, out, cap);
}
void br_say(void)
{
    char b[48];
    c_ov_item(C.ov_sel, b, sizeof b);
    static const char *const PLACE[5] = { "Starter sounds", "User library, your own samples", "Move library, the Move's own sounds", "", "S F Z library, the Multisampler module's instruments" };
    if (C.br.kind[C.ov_sel] == BR_BACK) say("Back");
    else if (C.br.place < 0) say("%s", C.br.multi && C.br.root[C.ov_sel % 3] == 1 ? "User library, your own instruments" : PLACE[C.br.root[C.ov_sel % 3] % 5]);     /* a place: its whole name, which the screen has no room for */
    else if (C.br.kind[C.ov_sel] == BR_DIR) say("%s, folder", b);
    else say("%s", b);
}
/* the list on the sound a pad holds: its place, its folder and its row. Nowhere to be found: where the browser was */
static void br_seek(const char *path)
{
    char rel[400], name[160];
    int p, i;
    if (C.br.multi && path && !mu_is_file(path))        /* a MULTI that names no instrument yet: from the top */
        path = 0;
    if (path && !strncmp(path, "builtin:", 8)) {
        C.br.place = 0, C.br.rel[0] = 0, C.ov_sel = 1 + clampi(atoi(path + 8), 0, FD_NBUILTIN - 1);
        br_fill();
        C.br.loaded = C.ov_sel;
        return;
    }
    for (p = 0; p < (C.br.multi ? 4 : 2) && path && path[0]; p++)
        if ((!C.br.multi || p == 0 || p == 3) && so_lib_where(p, path, rel, (int)sizeof rel, name, (int)sizeof name)) {
            C.br.place = p + 1;
            snprintf(C.br.rel, sizeof C.br.rel, "%s", rel);
            C.ov_sel = 0;
            br_fill();
            for (i = 0; i < C.ov_n; i++)
                if (C.br.kind[i] == BR_SOUND && !strcmp(C.browse[i], name))
                    C.ov_sel = C.br.loaded = i;
            return;
        }
    C.ov_sel = 0;
    br_fill();
    if (C.br.place >= 0 && C.ov_n > 1)                  /* a folder: the row after Back */
        C.ov_sel = 1;
}
/* the chosen zone taken out: a step of undo */
void zone_remove(void)
{
    const fd_track *k = T();
    char nm[24];
    if (!k->nzone) {
        toast("NO ZONES", "");
        say("ZONES has no zones yet. Add a sound first");
        return;
    }
    { char zn[40]; snprintf(nm, sizeof nm, "%.11s", c_zone_name(C.trk, k->zsel, zn, sizeof zn)); }
    keep("ZONE");
    if (!clipx(FC_ZONE, C.trk, -1, 2, k->zsel, 0, 0))
        g_keep = 0;                                     /* (refused: no step of undo waits on it) */
    else {
        toast("REMOVED", nm);
        say("Zone removed. Zones left: %d", k->nzone);
    }
}
/* a radio's station (808): one that plays its track holds no sound yet; and one that keeps a sound, how much of it */
static void br_was_radio(void)
{
    C.br.waslen = c_radio(C.br.t) && C.br.slot >= 0 ? P.t[C.br.t].sblob[RXB_KEPT + (C.br.slot & 7)] : 0;
    if (c_radio(C.br.t) && !C.br.waslen)
        C.br.was[0] = 0;
}
static void br_open(void)
{
    const fd_track *t = T();
    C.br.t = C.trk, C.br.slot = t->type == TY_KIT ? m_cur_slot(t) : t->type == TY_SAMPLER ? 0 : t->type == TY_SYNTH && t->engine == EN_ELASTI ? el_place(t->synth) : c_radio(C.trk) ? C.rx_stn & 7 : -1;      /* (a kit: the chosen pad's chosen layer; an ELASTICAT: the one of its sixteen its SAMPLE value names, docs/M0-AUDIT.md 110) */
    C.br.multi = t->type == TY_SYNTH && t->engine == EN_MULTI;
    C.br.zones = is_zones(C.trk);                       /* ZONES: a press adds the sound as a new zone; nothing is loaded while the wheel walks */
    if (C.br.multi)
        C.br.slot = 0, C.br.place = -1, C.br.rel[0] = 0;
    else if (C.br.place == 4 || (C.br.zones && C.br.place == 0))     /* it was last among MULTI's instruments, or ZONES among the starter sounds it cannot hold: from the top */
        C.br.place = -1, C.br.rel[0] = 0;
    C.br.changed = 0, C.br.strike = 0, C.br.had = C.br.slot >= 0 && u_place_newest(C.br.t, C.br.slot);    /* (a step of that place's already: the browsing goes on with it, and Back reloads what it held) */
    snprintf(C.br.was, sizeof C.br.was, "%s", C.br.slot >= 0 ? t->slot[C.br.slot].path : C.br.zones && t->nzone ? t->slot[t->zsel & (FD_NSLOT - 1)].path : "");
    br_was_radio();
    br_seek(C.br.slot >= 0 || (C.br.zones && C.br.was[0] && strncmp(C.br.was, "builtin:", 8)) ? C.br.was : 0);     /* (ZONES: where the chosen zone's sound lies) */
}
/* the row's sound onto the pad; heard once, if the clock is stopped */
int br_load(int row)
{
    char path[1300];
    if (C.br.slot < 0 || !br_path(row, path, (int)sizeof path))
        return 0;
    if (strlen(path) >= sizeof P.t[0].slot[0].path) {
        toast("PATH", "TOO LONG");
        say("That file's path is too long for a project to keep");
        return 0;
    }
    if (!cmdq(FC_PAD_FILE, C.br.t, -1, -1, C.br.slot, 0, 0, 0, path, (int)strlen(path))) {
        refused();
        return 0;
    }
    C.br.loaded = row, C.br.changed = !C.br.multi;     /* (an instrument is kept by the press that loads it: Back has nothing to give back) */
    C.br.strike = Q.playing || C.br.multi ? 0 : C.now + 60u;          /* (after the control thread's next step has read the file) */
    return 1;
}
void br_enter(int row)
{
    if (C.br.place < 0)
        C.br.place = C.br.root[row % 3], C.br.rel[0] = 0;
    else {
        const size_t n = strlen(C.br.rel);
        snprintf(C.br.rel + n, sizeof C.br.rel - n, "%s%s", n ? "/" : "", C.browse[row]);
    }
    C.ov_sel = 0;
    br_fill();
    if (C.ov_n > 1)
        C.ov_sel = 1;
    if (C.br.kind[C.ov_sel] == BR_SOUND && C.br.slot >= 0 && !C.br.multi)      /* it rests on a sound: that one is the pad's in a moment, as a turn would make it */
        C.br.land = C.now;
    say("%s", C.br.place == 0 ? "Starter sounds" : C.br.rel[0] ? (strrchr(C.br.rel, '/') ? strrchr(C.br.rel, '/') + 1 : C.br.rel) : C.br.place == 1 ? "User library" : C.br.place == 4 ? "S F Z library" : "Move library");
    br_say();
}
/* a folder up; from a place's own top, the places. 0: it was at the top already */
int br_up(void)
{
    char from[160];
    int i;
    if (C.br.place < 0)
        return 0;
    if (C.br.rel[0]) {
        char *cut = strrchr(C.br.rel, '/');
        snprintf(from, sizeof from, "%s", cut ? cut + 1 : C.br.rel);
        if (cut) *cut = 0;
        else C.br.rel[0] = 0;
        C.ov_sel = 0;
        br_fill();
        for (i = 0; i < C.ov_n; i++)                    /* on the folder it came out of */
            if (C.br.kind[i] == BR_DIR && !strcmp(C.browse[i], from))
                C.ov_sel = i;
    } else {
        const int was = C.br.place;
        C.br.place = -1, C.ov_sel = 0;
        br_fill();
        for (i = 0; i < C.ov_n; i++)
            if (C.br.root[i] == was)
                C.ov_sel = i;
    }
    br_say();
    return 1;
}
/* the Back button: up, and from the top out, the pad given back what it held */
void br_back(void)
{
    if (br_up())
        return;
    C.ov = OV_NONE;
    if (C.br.changed && C.br.slot >= 0) {
        if (!C.br.had && u_place_newest(C.br.t, C.br.slot))     /* the step the browsing made: undone, the place has what it held (docs/M0-AUDIT.md 132) */
            cmdq(FC_UNDO, -1, -1, -1, 0, 0, 0, 0, 0, 0);
        else if (C.br.was[0])
            cmdq(FC_PAD_FILE, C.br.t, -1, -1, C.br.slot, C.br.waslen, 0, 0, C.br.was, (int)strlen(C.br.was));
        else if (c_radio(C.br.t))                       /* (a station that played its track) */
            cmd(FC_PAD_BUILTIN, C.br.t, -1, C.br.slot, 16, 1, 0);
        else if (P.t[C.br.t].type == TY_KIT)
            cmd(FC_PAD_CLEAR, C.br.t, -1, C.br.slot, 0, 0, 0);
        C.br.changed = 0;
    }
    say_view();
}
/* the wheel moved the list: where it rests is loaded a moment later */
void br_moved(int d)
{
    C.br.moved = C.now, C.br.dir = d > 0 ? 1 : -1;
    C.br.land = C.br.kind[C.ov_sel] == BR_SOUND && C.br.slot >= 0 && C.ov_sel != C.br.loaded && !C.br.multi ? C.now : 0;      /* (an instrument is read only when it is asked for: it can be very large) */
    C.br.strike = 0;
}
/* another pad of the kit pressed while browsing: the browser is that pad's now, and what the first took is kept */
void br_target(int slot)
{
    if (slot == C.br.slot || C.br.t != C.trk)
        return;
    C.br.slot = slot, C.br.changed = 0, C.br.strike = 0, C.br.had = u_place_newest(C.br.t, slot);
    snprintf(C.br.was, sizeof C.br.was, "%s", P.t[C.br.t].slot[slot].path);
    br_was_radio();
    br_seek(C.br.was);
}
void br_tick(void)
{
    if (C.br.off && C.now >= C.br.off) {                /* the note the browser struck ends, whatever has happened since */
        cmd(FC_PAD, C.br.note_t, -1, C.br.note_p, 0, 0, 0);
        C.br.off = 0;
    }
    if (C.ov != OV_BROWSE) {
        C.br.land = C.br.strike = 0;
        return;
    }
    if (C.br.land && C.now - C.br.land >= 120u) {
        C.br.land = 0;
        br_load(C.ov_sel);
    }
    if (C.br.strike && C.now >= C.br.strike) {
        C.br.strike = 0;
        if (!Q.playing && C.br.slot >= 0) {             /* heard once: the clock is stopped, so nothing else will play it */
            if (C.br.off)
                cmd(FC_PAD, C.br.note_t, -1, C.br.note_p, 0, 0, 0);
            C.br.note_t = C.br.t, C.br.note_p = P.t[C.br.t].type == TY_KIT ? 36 + C.br.slot : c_radio(C.br.t) ? 60 + C.br.slot : 60;      /* (a radio's: that station, tuned in) */
            C.br.struck++;
            cmd(FC_PAD, C.br.note_t, -1, C.br.note_p, 100, 0, 0);
            C.br.off = C.now + 350u;
        }
    }
}
int c_browse_kind(int row) { return row >= 0 && row < C.ov_n ? C.br.kind[row] : -1; }

/* A return's or the master's target (an effect's options list, the modulators' list, its own list: C.fx_sx, C.mod_sx,
 * C.trow_sx) belongs to the list open on it: with no list open there is none, and a track's list never inherits it
 * (BETA-18-REVIEW A1, docs/M0-AUDIT.md 284) */
void sx_target_sweep(void)
{
    if (C.ov == OV_NONE)
        C.fx_sx = C.mod_sx = 0, C.trow_sx = 0;
}
void trk_lists(void) { C.fx_sx = C.mod_sx = 0, C.trow_sx = 0; }     /* a track's own list about to open: the track's */
void rec_end(void);
/* What a change of side leaves behind: the mode's quick click and Shift + Note (the tracks, or the returns and the
 * master) both end Sampling Mode, put a layout being tried back, close any list, let go of held steps and Loop, and
 * drop a return's list target (C8, 284) */
void view_reset(void)
{
    if (C.sampling) {                                   /* out of Sampling Mode first, its recording ended and kept */
        if (c_rec_busy())
            rec_end();
        C.sampling = 0, C.rec_pad = -1;
    }
    if (C.ov == OV_LAYOUT)
        lay_back();
    C.ov = OV_NONE, C.trig_view = 0, C.pads_view = 0, C.tset = 0, C.loop_latch = 0, C.mapv = C.grab = 0;
    memset(C.step, 0, sizeof C.step);
    C.loop.down = 0;                                    /* (Loop held across the change is neither side's click) */
    trk_lists();
}
void ov_open(int ov)
{
    C.ov = ov, C.ov_sel = 0, C.ov_step = -1, C.ov_edit = 0, C.ov_open_t = C.now;
    if (ov != OV_FXOPT && ov != OV_FX && ov != OV_LIB)  /* (a strip's effect's options list, and the lists it opens, are the strip's; any other list is a track's: 264) */
        C.fx_sx = 0;
    C.col_run = 0;
    C.br.moved = C.now, C.br.dir = 0;                   /* (every list is drawn as the sound browser is, and slides as it does) */
    switch (ov) {
    case OV_ARRI: C.ov_n = arri_list_n(); break;
    case OV_SETUP: C.ov_n = ST_N; break;
    case OV_RECM:                                       /* its own name aloud, as the settings say theirs (docs/BETA19-SPEC.md 6) */
        C.ov_n = RM_N;
        say("Record settings");
        ov_say();
        return;
    case OV_TRACK:
        C.ov_n = 0;
        if (C.trow_sx) {                                /* a return's or the master's (281): its effects racks; NAME is not there, a return keeps its name */
            C.trow[C.ov_n++] = TR_LOADR;
            if (fx_count(FD_NT + C.trow_sx - 1))
                C.trow[C.ov_n++] = TR_SAVER;
            break;
        }
        C.trow[C.ov_n++] = TR_NAME, C.trow[C.ov_n++] = TR_COPY, C.trow[C.ov_n++] = TR_WIPE;
        C.trow[C.ov_n++] = T()->type == TY_EMPTY ? TR_ADD : TR_REMOVE;
        if (T()->type == TY_KIT || T()->type == TY_SYNTH)
            C.trow[C.ov_n++] = TR_PRESETS;
        C.trow[C.ov_n++] = TR_LOADR;                    /* the track as a rack (docs/DEVICES-PLAN.md 9.3); an effects rack on every kind of track (281) */
        if (T()->type == TY_KIT || T()->type == TY_SYNTH)
            C.trow[C.ov_n++] = TR_SAVER;
        if (fx_count(C.trk))                            /* its audio effects alone, as an effects rack (281) */
            C.trow[C.ov_n++] = TR_SAVEFX;
        C.trow[C.ov_n++] = TR_COLOUR;                   /* last (docs/ARRANGER-FEEDBACK-SPEC.md 2, 549) */
        break;
    case OV_TRKTO:
        C.ov_n = FD_NT - 1;
        if (C.trkto_for) {                              /* for slices: it opens on the first track that holds nothing */
            int r;
            for (r = 0; r < FD_NT - 1 && P.t[trkto_at(r)].type != TY_EMPTY; r++)
                ;
            C.ov_sel = r < FD_NT - 1 ? r : 0;
        }
        break;
    case OV_MACRO: C.ov_n = 2; break;
    case OV_ROUTE: {                                    /* the master first for sound; then every other track that can take it */
        int u;
        C.ov_n = 0;
        if (!C.rt_notes)
            C.rt_row[C.ov_n++] = 0;
        for (u = 0; u < FD_NT; u++)
            if (u != C.trk && P.t[u].type != TY_EMPTY && (!C.rt_notes || P.t[u].type != TY_AUDIO))
                C.rt_row[C.ov_n++] = (int8_t)(u + 1);
        break;
    }
    case OV_LAYOUT: {                                   /* the layouts this kind of track has, in the owner's order. It opens on the one the track has */
        static const uint8_t KIT[4] = { LK_PITCH, LK_VEL, LK_LAYERS, LK_BOTH }, KEYS[4] = { LY_INKEY, LY_CHROM, LY_KEYS, LY_OCT4 };
        const int kit = T()->type == TY_KIT, own = T()->type != TY_SYNTH ? -1 : T()->engine == EN_STRUM ? LY_STRUM : T()->engine == EN_BRACKISH ? LY_TANKS : T()->engine == EN_BADREC ? LY_RADIO : -1;
        int i;
        lay_seen();
        C.ov_n = own >= 0 ? 5 : 4, C.lay_was = kit ? (T()->layout < LK_N ? T()->layout : LK_VEL) : T()->layout % LY_N;    /* (STRUM's own layout, for STRUM alone, and BRACKISH's for it) */
        for (i = 0; i < C.ov_n; i++) {
            C.lay_row[i] = kit ? KIT[i] : i < 4 ? KEYS[i] : (uint8_t)own;
            if (C.lay_row[i] == C.lay_was)
                C.ov_sel = i;
        }
        break;
    }
    case OV_ENGINE: {                                   /* every instrument a synth track can hold, the engine's own and those from outside */
        int e;
        for (C.ov_n = 0, e = 0; e < r_engines() && C.ov_n < 48; e++)
            if (r_is_engine(e)) {
                if (T()->engine == e)
                    C.ov_sel = C.ov_n;
                C.fx_kind[C.ov_n++] = (uint8_t)e;
            }
        break;
    }
    case OV_ADDI: {                                     /* what an empty track can be given: a Drum Rack, a sampler, each synth, the audio player */
        int e;
        C.ov_n = 0;
        C.fx_kind[C.ov_n++] = ADDI_KIT, C.fx_kind[C.ov_n++] = ADDI_SMP;
        for (e = 0; e < r_engines() && C.ov_n < 47; e++)
            if (r_is_engine(e))
                C.fx_kind[C.ov_n++] = (uint8_t)e;
        C.fx_kind[C.ov_n++] = ADDI_AUDIO;
        break;
    }
    case OV_PADFN: C.ov_n = 4; break;
    case OV_PTOOLS:                                     /* a kit's chosen pad: baked, and its sound trimmed or made loud; a sampler's sound: the last two */
        C.ov_n = 0;
        if (T()->type == TY_KIT)
            C.ptool[C.ov_n++] = PT_BAKE, C.ptool[C.ov_n++] = PT_BAKENEW;
        C.ptool[C.ov_n++] = PT_TRIM, C.ptool[C.ov_n++] = PT_NORM;
        break;
    case OV_PMENU: C.ov_n = 9; break;
    case OV_NAME: C.ov_n = 1; break;
    case OV_PROJ:                                       /* the projects there are, to load one. It opens on the open one */
        C.nbrowse = app_proj_list(C.browse, C.proj_col, NBROWSE - 2);   /* (the folder and the colours read with the lock given back: docs/M0-AUDIT.md 484) */
        C.ov_n = C.nbrowse, C.sure = 0;
        for (C.ov_sel = 0; C.ov_sel < C.nbrowse - 1 && strcmp(C.browse[C.ov_sel], st_project_name()); C.ov_sel++)
            ;
        break;
    case OV_TYPE: C.ov_n = TY_N, C.ov_sel = T()->type; break;
    case OV_FX: {                                       /* every kind of effect there is, the engine's own and those from outside */
        int k;
        for (C.ov_n = 0, k = 1; k < 128 && C.ov_n < 48; k++)
            if (r_type_ins(k) && !r_retired(k)) {       /* (not one retired after the review of the effects) */
                if (C.fx_at >= 0 && fxo_kind() == k)
                    C.ov_sel = C.ov_n;                  /* replacing: the list opens on the one that is there (a strip's too, 264) */
                C.fx_kind[C.ov_n++] = (uint8_t)k;
            }
        break;
    }
    case OV_FXOPT: C.ov_n = fxopt_n() + 2; break;
    case OV_MFX: {                                      /* the MIDI effects there are (docs/DEVICES-PLAN.md 1.1) */
        int k;
        for (C.ov_n = 0, k = MZ_NONE + 1; k < r_mfxs() && C.ov_n < 48; k++) {
            if (!r_type_mfx(k))
                continue;                               /* (past the engine's own: only those from outside that are MIDI effects) */
            if (C.fx_at >= 0 && T()->mfx[C.fx_at & (FD_NMFX - 1)] == k)
                C.ov_sel = C.ov_n;                      /* replacing: the list opens on the one that is there */
            C.fx_kind[C.ov_n++] = (uint8_t)k;
        }
        break;
    }
    case OV_MFXOPT: C.ov_n = mfxopt_n(); break;
    case OV_MOD: {                                      /* the modulators there are (docs/DEVICES-PLAN.md 1.2) */
        int k;
        for (C.ov_n = 0, k = MO_NONE + 1; k < MO_N; k++) {
            if (C.fx_at >= 0 && m_mm(&P, C.mod_sx ? FD_NT + C.mod_sx - 1 : C.trk)->mod[C.fx_at & (FD_NMOD - 1)] == k)
                C.ov_sel = C.ov_n;                      /* replacing: the list opens on the one that is there */
            C.fx_kind[C.ov_n++] = (uint8_t)k;
        }
        break;
    }
    case OV_MODOPT: C.ov_n = MD_N; break;
    case OV_PATCH: pt_stage(0, 0); break;
    case OV_WTAB: C.ov_n = WV_NTAB, C.ov_sel = pt_get(WV_TAB + 12 * (C.fx_at & 1)) % WV_NTAB; break;
    case OV_MODMAP: {                                   /* what the modulator moves, a row each */
        if (!mm_build()) {
            C.ov = OV_NONE;
            toast(mod_name(C.fx_at), "MOVES NOTHING");
            say("%s moves nothing yet. MAP, in its list, maps it", mod_name(C.fx_at));
            return;
        }
        break;
    }       /* .. and its presets: loaded, saved; and itself, copied and pasted (docs/M0-AUDIT.md 127) */
    case OV_SHEET:                                      /* a synth's presets; a kit's pad and the kit itself */
        C.ov_n = 0;
        if (c_bk_thrown(C.trk) || c_radio(C.trk))       /* BRACKISH: what a step has thrown, kept as the player's own; only while something is thrown (760). BAD RECEPTION: this moment, on a pad (808) */
            C.sheet[C.ov_n++] = SH_KEEP;
        if (c_radio(C.trk))                             /* .. and what one of its stations plays */
            C.sheet[C.ov_n++] = SH_STN;
        if (is_zones(C.trk))                            /* ZONES: a sound as a new zone, and the chosen zone taken out (docs/DEVICES-PLAN.md 4) */
            C.sheet[C.ov_n++] = SH_ZADD, C.sheet[C.ov_n++] = SH_ZDEL;
        if (T()->type == TY_SYNTH)                      /* and its chains: the synth with the track's effects (docs/M0-AUDIT.md 139) */
            C.sheet[C.ov_n++] = SH_LOADP, C.sheet[C.ov_n++] = SH_SAVEP, C.sheet[C.ov_n++] = SH_LOADC, C.sheet[C.ov_n++] = SH_SAVEC;
        else if (T()->type == TY_KIT)
            C.sheet[C.ov_n++] = SH_SRC, C.sheet[C.ov_n++] = SH_LOADK, C.sheet[C.ov_n++] = SH_SAVEK,
            C.sheet[C.ov_n++] = SH_LOADC, C.sheet[C.ov_n++] = SH_SAVEC;     /* a chain: the kit with the track's effects (docs/M0-AUDIT.md 138) */
        if ((T()->type == TY_SYNTH || T()->type == TY_KIT) && fx_count(C.trk))     /* .. its audio effects alone, as an effects rack, under SAVE RACK (281) */
            C.sheet[C.ov_n++] = SH_SAVEF;
        if (T()->type == TY_KIT)
            C.sheet[C.ov_n++] = SH_MACROS;
        if (!C.tset && T()->type != TY_AUDIO && T()->type != TY_EMPTY) {       /* what its values can follow (docs/M0-AUDIT.md 99); not from the track's own list, which is of the track whole */
            C.sheet[C.ov_n++] = SH_RND, C.sheet[C.ov_n++] = SH_EXP;
            if (T()->type == TY_KIT)
                C.sheet[C.ov_n++] = SH_MAC;
        }
        if (!C.tset && T()->type != TY_EMPTY && T()->type != TY_KIT) {       /* every track's macros, and what they hold (docs/DEVICES-PLAN.md 1.3) */
            C.sheet[C.ov_n++] = SH_MACROS;
            C.sheet[C.ov_n++] = SH_MAC;
        }
        if (T()->type != TY_AUDIO)                      /* the device itself, to another track (an audio track's player is not copied: its effects are) */
            C.sheet[C.ov_n++] = SH_COPY;
        C.sheet[C.ov_n++] = SH_PASTE;
        break;
    case OV_STN:
        C.ov_n = RXL_N, C.ov_sel = rx_kept_len(C.trk, C.rx_stn) ? RXL_BARS : RXL_TRACK;
        rx_choose(C.rx_stn), ov_say();
        return;
    case OV_LIB: C.ov_n = C.nbrowse; break;             /* (lib_open has read the folder) */
    case OV_RET: {                                      /* what a return can hold: its own three, then every kind of effect a chain can hold. It opens on what it holds */
        const int bus = C.fx_at & 1;
        int k, n = 0;
        C.ov_sel = P.ret[bus] % 3;
        for (k = 1; k < 128 && n < 48; k++)
            if (r_type_ins(k) && !r_retired(k)) {
                if (P.ret_ins[bus] == k)
                    C.ov_sel = 3 + n;
                C.fx_kind[n++] = (uint8_t)k;
            }
        C.ov_n = 3 + n;
        break;
    }
    case OV_SEQ:                                        /* the sequencers this track can have: LANES is a kit's. It opens on the one it has */
        C.ov_n = T()->type == TY_KIT ? 3 : 2;
        for (C.ov_sel = 0; C.ov_sel < C.ov_n - 1 && seq_at(C.ov_sel) != T()->seq; C.ov_sel++)
            ;
        break;
    case OV_TOOLS: C.ov_n = tools_sound() ? 1 : TOOL_SLICE; break;       /* notes have seven; a clip of sound has one, which cuts it onto a kit */
    case OV_SRC: {                                      /* what the chosen pad can hold: a sample, or one of the drum synth's sounds. It opens on what it holds */
        const fd_slot *sl = &T()->slot[m_cur_slot(T())];
        C.ov_n = 1 + m_drum_preset_n();
        C.ov_sel = sl->src == SRC_DRUM ? 1 + clampi(!strncmp(sl->path, "drum:", 5) ? atoi(sl->path + 5) : 0, 0, m_drum_preset_n() - 1) : 0;
        break;
    }
    case OV_BROWSE:
        br_open();
        say("%s", C.br.multi ? "Instruments" : T()->type == TY_KIT ? "Sounds for the pad" : T()->type == TY_AUDIO ? "Sounds for the clip" : c_radio(C.trk) ? "Sounds for the station" : "Sounds");
        br_say();
        return;
    default: C.ov_n = 0; break;
    }
    say("%s", c_ov_title());
    if (ov == OV_NAME)                                  /* the name is said by what opened it, once it is filled in: here it is still empty */
        return;
    if (ov != OV_TEMPO)
        ov_say();
    else
        say("Tempo: %.1f", (double)P.bpm);
}
