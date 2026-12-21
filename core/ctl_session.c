/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* The control layer (core/ctl_core.c), its part: the Shift map, tracks, the mixer on the pads, Session Mode.
 * What the parts share is in core/ctl_int.h */
#include "ctl_int.h"

/* ------------------------------------------------------------------ the Shift map (11; docs/M0-AUDIT.md 89)
 * The owner's sixteen, by the step's number: 1 projects, 2 settings, 3 the track's settings, 4 its type, 5 the tempo,
 * 6 the metronome, 7 another device in the chosen one's place, 8 the pad layout, 9 the scale, 10 how the pads answer
 * (not built), 11 the chosen device's power, 12 the mixer, 13 tools, 14 a new clip, 15 the loop doubled, 16 clip tools.
 * Three behaviours: a list (as the sound browser is drawn, Back leaves), a page of knobs (Back leaves), or done at
 * once. Shift may be let go as soon as the step is down. The same shortcut again closes what it opened. */
static const uint8_t SHIFT_LIVE[16] = { 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1 };
static int arp_slot(int t);
int c_shift_live(int i)
{
    const int ty = T()->type;
    if (c_arr() && i >= 0 && i < 16)                    /* the arranger: 1, 2, 3, 5, 6, 12 as today; 15 the chosen item again after itself (622) */
        return i == 0 || i == 1 || i == 2 || i == 4 || i == 5 || i == 11 || (i == 13 && (c_arr_row() >= FD_NT || P.t[c_arr_row()].type != TY_AUDIO)) || (i == 14 && C.arr_nsel == 1);
    if ((c_sview() || c_ssview()) && i >= 0 && i < 16)  /* among the returns: 3, 4, 7 to 10 and 13 have no job (34 E) */
        return !(i == 3 || i == 6 || i == 7 || i == 8 || i == 9 || i == 12);      /* (3: the return's own list, 281) */
    if (i < 0 || i > 15 || !SHIFT_LIVE[i])
        return 0;
    if (i == 7 || i == 8) return ty != TY_AUDIO && !(i == 8 && ty == TY_KIT);     /* an audio track's pads play nothing; a kit has no scale */
    if (i == 12) return ty == TY_KIT || ty == TY_SAMPLER;
    if (i == 10) return arp_slot(C.trk) >= 0 || C.dev[C.trk] == DV_SEQ || C.dev[C.trk] == DV_SOUND || DV_INS_SLOT(C.dev[C.trk]) >= 0 || DV_MFX_SLOT(C.dev[C.trk]) >= 0;
    return 1;
}
static int arp_slot(int t)                              /* the track's first ARP or REPEAT, -1: none (DEVICES-PLAN.md 1.1.1) */
{
    int s;
    for (s = 0; s < FD_NMFX; s++)
        if (P.t[t].mfx[s] == MZ_ARP || P.t[t].mfx[s] == MZ_REPEAT)
            return s;
    return -1;
}
int c_shift_open(int i)
{
    if (i == 10 && arp_slot(C.trk) >= 0)               /* Shift + Step 11 on a track with an arp or a Repeat: lit while it is on */
        return !(P.t[C.trk].moff >> arp_slot(C.trk) & 1);
    return (C.ov && C.ov_step == i) || (i == 2 && C.tset) || (i == 8 && C.pads_view && !C.ov) || (i == 11 && C.mixer && !C.ov);
}
void back_click(void);
void shift_step(int i)
{
    const fd_clip *c = c_clip();
    const int t = C.trk;
    int k;
    if (C.ov == OV_BROWSE)                              /* a sound is being chosen: that is ended with Back or a press first */
        return;
    if (c_arr() && arri_shift_step(i))                  /* the arranger's own and its dark ones (622) */
        return;
    if ((c_sview() || c_ssview()) && i != 0 && i != 1 && i != 4 && i != 5 && i != 11) {     /* among the returns (34 E): 1, 2, 5, 6, 12 as ever; the rest the strip's, or dark and said why */
        const int s = C.strk;
        if (i == 10) {                                  /* 11: the marked effect on or off */
            const int b = C.sxsel[s];
            if (b >= 1 && b <= m_sx_n(&P, s) && sx_fx(s, 3, b - 1, m_sx_off(&P, s, b - 1) ? 1.0f : 0.0f))
                say("%s %s", m_sx_dev(&P, s, b - 1)->say, m_sx_off(&P, s, b - 1) ? "off" : "on");
            else
                say("Mark an effect in the chain to switch it");
        } else if (i == 13) {                           /* 14: a new clip, the first empty one */
            for (k = 0; k < FD_NC && !m_clip_empty(&P.sclip[s][k]); k++)
                ;
            if (k == FD_NC)
                msg("NO EMPTY", "CLIP");
            else if (cmd(FC_LAUNCH, FD_NT + s, k, 4, 0, 0, 0))     /* chosen, as a track's new clip is (275) */
                C.spage[FD_NT + (s)] = 0, say("%s clip %d, new", sx_name(s), k + 1);
        } else if (i == 14) {                           /* 15: its loop doubled */
            keep("DOUBLE LOOP");
            if (cmd(FC_SCLIP, -1, -1, s, 9, 0, 0))
                say("Loop doubled, %d steps", c_clip()->len);
        } else if (i == 15)                             /* 16: the clip tools, the track's belt on its steps (278) */
            ov_open(OV_TOOLS);
        else if (i == 2 && C.ov == OV_TRACK && C.ov_step == 2)      /* 3 again: closed, as Back closes it */
            back_click();
        else if (i == 2) {                              /* 3: the return's own list, as a track's (281): LOAD RACK, SAVE RACK, its effects racks */
            if (C.ov)
                back_click();
            C.trow_sx = (uint8_t)(1 + s);
            ov_open(OV_TRACK);
            C.ov_step = 2;
            ov_say();
        }
        else
            say("%s", i == 3 ? "The returns and the master have no type to change"
                      : i == 6 ? "The returns and the master hold no instrument" : i == 7 || i == 8 || i == 9 ? "The pads have no job among the returns and the master"
                      : "The tools are for a track's notes");
        return;
    }
    if (C.ov == OV_PADFN && i == 9 && C.now - C.ov_open_t < FD_DOUBLE_MS + FD_HOLD_MS) {   /* Step 10 twice, quickly: fixed and played change places at once */
        C.pf_fixed = !C.pf_fixed;
        C.ov = OV_NONE;
        msg("VELOCITY", C.pf_fixed ? "FIXED" : "PLAYED");
        return;
    }
    if (C.ov && C.ov_step == i && i != 4) {             /* the same shortcut again: closed, as Back closes it */
        C.ov_edit = 0;
        back_click();
        return;
    }
    if (!c_shift_live(i)) {
        if (i == 8) msg("A KIT HAS", "NO SCALE");
        else if (i == 7) msg("NO PADS", "TO LAY OUT");
        else if (i == 12) msg("NO TOOLS", "FOR THIS");
        else if (i == 10) msg("NOTHING", "TO SWITCH");
        return;
    }
    if (C.ov && !(C.ov == OV_TEMPO && i == 4))          /* another list is open: left as Back leaves it, and this one opens */
        back_click();
    switch (i) {
    case 0: ov_open(OV_PMENU); break;
    case 1: ov_open(OV_SETUP); break;
    case 2:                                             /* the track's settings: a page, over any view */
        C.tset = !C.tset;
        if (C.tset)
            C.pads_view = C.trig_view = 0;
        say_view();
        return;
    case 3: ov_open(OV_TYPE); break;
    case 4:
        if (C.ov == OV_TEMPO) {                         /* each further press is a tap of the tempo */
            if (C.ntap && C.now - C.tap[(C.ntap - 1) & 3] > 2000u)
                C.ntap = 0;
            C.tap[C.ntap & 3] = C.now, C.ntap++;
            if (C.ntap >= 2) {
                const int n = C.ntap > 4 ? 4 : C.ntap;
                const uint32_t span = C.now - C.tap[(C.ntap - n) & 3];
                if (span > 0)
                    cmd(FC_TEMPO, -1, -1, 0, 0, 0, clampf(60000.0f * (float)(n - 1) / (float)span, 40, 240));
                say("Tempo: %.1f", (double)P.bpm);
            }
            return;
        }
        ov_open(OV_TEMPO), C.ntap = 0;
        break;
    case 5:
        cmd(FC_METRONOME, -1, -1, !P.metro, 0, 0, 0);
        msg("METRONOME", P.metro ? "ON" : "OFF");
        return;
    case 6: {                                           /* what could stand in the chosen device's place */
        const int dv = C.dev[t], slot = DV_INS_SLOT(dv), ty = T()->type;
        trk_lists();                                    /* (the track's: never a return's list left open before, 284) */
        if (slot >= 0 || dv == DV_ADD) C.fx_at = slot, ov_open(OV_FX);
        else if (DV_MFX_SLOT(dv) >= 0 || dv == DV_MADD) C.fx_at = DV_MFX_SLOT(dv), ov_open(OV_MFX);      /* a MIDI effect, or their +: the MIDI effects */
        else if (DV_MOD_SLOT(dv) >= 0 || dv == DV_MODADD) C.fx_at = DV_MOD_SLOT(dv), C.mod_sx = 0, ov_open(OV_MOD);   /* a modulator, or their +: the modulators */
        else if (dv == DV_SEQ && ty != TY_AUDIO) ov_open(OV_SEQ);
        else if (dv == DV_SOUND && ty == TY_EMPTY) ov_open(OV_ADDI);
        else if (dv == DV_SOUND && ty == TY_SYNTH) ov_open(OV_ENGINE);
        else if (dv == DV_SOUND && ty == TY_KIT) ov_open(OV_SRC);
        else if (dv == DV_SOUND) ov_open(OV_BROWSE);
        else {
            msg(c_dev(t)->name, "STAYS");
            return;
        }
        toast("CHANGE", c_ov_title()[0] ? c_ov_title() : "SOUND");      /* what the list is for, for a moment (the owner, docs/M0-AUDIT.md 92) */
        break;
    }
    case 7: ov_open(OV_LAYOUT); break;
    case 8:                                             /* the scale: the pads' own page, with the root and the octave. Again or Back closes */
        C.pads_view = !C.pads_view, C.trig_view = C.tset = 0;
        say_view();
        return;
    case 9: ov_open(OV_PADFN); break;                   /* how the pads answer the hand: the host's own */
    case 10: device_power(arp_slot(t) >= 0 ? DV_MFX1 + arp_slot(t) : C.dev[t]); return;     /* an arp or a Repeat on the track: it, on or off (DESIGN.md 7.6) */
    case 11:
        if (!C.mixer && C.mode == MODE_SESSION)         /* from Session Mode: the same pad mixer, and back to the clips when it closes (the owner, docs/M0-AUDIT.md 226) */
            C.mode = MODE_NOTE, C.mix_from = 1;
        C.mixer = !C.mixer, C.tset = 0, C.mixbank = 0;
        C.spg = SP_LEVEL;
        if (!C.mixer && C.mix_from)
            C.mode = MODE_SESSION, C.spg = SP_CLIP, C.mix_from = 0;
        say(C.mixer ? "Mixer" : "Mixer off");
        return;
    case 12: ov_open(OV_PTOOLS); break;
    case 13:
        for (k = 0; k < FD_NC; k++)
            if (!c_clip_has(C.trk, k))
                break;
        if (k == FD_NC) {
            msg("NO EMPTY", "CLIP");
            return;
        }
        if (Q.playing && c_rec_takes(C.trk)) {          /* the clock running: recorded into from its LAUNCH AT on, growing a bar at a time, until Record or Play (the owner, 576) */
            int b;
            for (b = 0; b < FD_NC && !fd_clip_blank(&P.t[C.trk].clip[b]); b++)
                ;
            if (b < FD_NC) {
                C.spage[C.trk] = 0;
                if (cmd(FC_LAUNCH, C.trk, b, 4, 0, 0, 0))     /* chosen first: the new clip goes into the chosen slot */
                    c_rec_new();
                return;
            }
        }
        {
            const float speed = c->speed;
            cmd(FC_LAUNCH, C.trk, k, 2, 0, 0, 0);       /* chosen, and playing from the next bar */
            if (speed != 5)                             /* at the speed of the one it was made from. At the plain speed the slot stays a new one: Record and Play record a clip that grows into it (576) */
                cmdq(FC_PARAM_SET, C.trk, k, DV_SEQ, CL_SPEED, -1, 0, speed, 0, 0);
        }
        C.spage[C.trk] = 0;
        {
            char a[12];
            snprintf(a, sizeof a, "CLIP %d", k + 1);
            msg("NEW", a);
        }
        return;
    case 14:
        if (m_clip_start(c) + 2 * c->len > FD_NS) {
            msg("LOOP", "TOO LONG");
            return;
        }
        keep("DOUBLE LOOP");
        clip(FC_CLIP_OP, 1, 0, 0, 0);
        msg("LOOP", "DOUBLED");
        return;
    case 15: ov_open(OV_TOOLS); break;                  /* what edits the clip's notes: the wheel chooses, knob 1 sets how much, a press does it */
    default: return;
    }
    if (C.ov)
        C.ov_step = i;
}

/* ------------------------------------------------------------------ tracks (4) */
void track_select(int t)
{
    C.trk = clampi(t, 0, FD_NT - 1);
    C.bank = C.trk / 4;
    oc_none();                                          /* (an own clip opened from the arranger is let go: its session clip again, 622) */
    C.indev[C.trk] = 0;                                 /* back at the chain, the wheel on the device last entered */
    C.tpop_until = C.now + 1000u, C.tpop_trk = C.trk;   /* the track popup: number, type, preset */
    C.trig_view = 0, C.pads_view = 0, C.ghost = 0, C.ov = OV_NONE, C.mapv = C.grab = 0;
    if (C.spage[C.trk] >= c_clip()->pages)
        C.spage[C.trk] = c_clip()->la;
    say_view();
}

void track_mute(int t, int solo)
{
    char a[12];
    snprintf(a, sizeof a, "TRACK %d", t + 1);
    if (solo) {
        cmd(FC_TRACK_SOLO, t, -1, !P.t[t].solo, 0, 0, 0);
        msg(a, P.t[t].solo ? "SOLO" : "SOLO OFF");
    } else {
        cmd(FC_TRACK_MUTE, t, -1, !P.t[t].mute, 0, 0, 0);
        msg(a, P.t[t].mute ? "MUTED" : "UNMUTED");
    }
}

/* Mute and a pad of a kit: that pad silenced, or heard again; with Shift, heard alone (docs/M0-AUDIT.md 77) */
void pad_mute(int t, int slot, int solo)
{
    const fd_track *k = &P.t[t];
    const uint32_t bit = 1u << (slot & (FD_NPAD - 1));
    char a[12];
    snprintf(a, sizeof a, "PAD %d", slot + 1);
    if (solo) {
        cmd(FC_PAD_SOLO, t, -1, slot, !(k->psolo & bit), 0, 0);
        msg(a, k->psolo & bit ? "SOLO" : "SOLO OFF");
    } else {
        cmd(FC_PAD_MUTE, t, -1, slot, !(k->pmute & bit), 0, 0);
        msg(a, k->pmute & bit ? "MUTED" : "UNMUTED");
    }
}

void level_pop(int t, int d)
{
    const fd_param *p = &dev_of(t, DV_MIX)->par[MX_LEVEL];
    char num[16], unit[8], sp[64], lab[16];
    param(t, DV_MIX, MX_LEVEL, clampf(P.t[t].level + (float)d * (c_shift() ? 0.0005f : 0.005f), 0, 1), -1);
    par_text(p, P.t[t].level, num, unit, sp);
    snprintf(lab, sizeof lab, "TRACK %d", t + 1);
    pop_text(lab, num, unit, P.t[t].level);
    say("Track %d level: %s decibels", t + 1, num);
}

btn g_ms[16];                                    /* the steps as S1 and S2 (mix_step_*) */
int held_sx(void)                                /* among the returns, a strip's button held: the strip, else -1 (263) */
{
    int i;
    if (c_arr())                                        /* the arranger's third bank: the returns' and the master's rows (620) */
        return (i = arr_held_row()) >= FD_NT ? i - FD_NT : -1;
    for (i = 0; c_sview() && C.mode == MODE_NOTE && i < 3; i++)
        if (C.trkb[i].down)
            return i;
    return -1;
}
int held_track(void)                             /* a track button held in Note Mode, or an odd step in Session */
{
    int i;
    if (c_sview() && C.mode == MODE_NOTE)               /* (the buttons are the returns' there: held_sx) */
        return -1;
    if (c_arr())                                        /* the arranger: a track's row (620) */
        return (i = arr_held_row()) < FD_NT ? i : -1;
    if (C.mode == MODE_NOTE) {
        for (i = 0; i < 4; i++)
            if (C.trkb[i].down)
                return C.bank * 4 + i;
    } else
        for (i = 0; i < 16; i += 2)
            if (g_ms[i].down)
                return i / 2;
    return -1;
}

/* ------------------------------------------------------------------ the mixer on the pads (docs/mockups/move-screen 19) */
int c_fad(void)
{
    return C.mode == MODE_NOTE && C.mixer && ((C.spg >= SP_LEVEL && C.spg <= SP_SB) || C.spg == SP_TRACK) && !C.ov && !C.tset && !C.sampling && !C.grab && !c_loop_mode();
}
int c_mix_steps(void) { return (C.mode == MODE_SESSION || c_fad()) && c_sx_strip() < 0; }     /* (a strip's page: its steps are its clip's, 236) */
int c_sx_strip(void);
/* A mixer's second bank (docs/mockups/move-screen 34 C, docs/M0-AUDIT.md 228): its first three columns RETURN A, RETURN B
 * and the MASTER. A column's value: in the first bank its track's; in the second LEVEL the strip's level, PAN a return's
 * pan, the sends none. 0: the column is empty */
int c_mixbank(void) { return C.mixbank && ((C.mode == MODE_NOTE && C.mixer) || C.mode == MODE_SESSION) && C.spg >= SP_TRACK && C.spg <= SP_SB; }
int c_mcol(int col, int pg, int *dv, int *id)
{
    if (!c_mixbank()) {
        *dv = DV_MIX, *id = MX_LEVEL + pg - SP_LEVEL;
        return col >= 0 && col < FD_NT;
    }
    if (col < 0 || col > 2 || (pg != SP_LEVEL && pg != SP_PAN) || (pg == SP_PAN && col == 2))
        return 0;
    *dv = DV_SMIX0 + col, *id = pg == SP_PAN;
    return 1;
}
const char *sx_name(int s);

/* a track chosen from the mixer: as its button chooses it, with no popup and no words, and the mixer stays */
void mix_choose(int t)
{
    if (t == C.trk)
        return;
    C.trk = t, C.bank = t / 4, C.indev[t] = 0, C.ghost = 0;
    C.trig_view = 0, C.pads_view = 0, C.mapv = 0;
    if (C.spage[t] >= c_clip()->pages)
        C.spage[t] = c_clip()->la;
}

/* Each column of pads is a track's fader. A held pad is a target: the value moves toward it, the harder the faster, and
 * stops where it is when the pad is let go. Two pads beside each other are the place between them. A hold lasts from a
 * column's first pad down to its last one up, and is one step of undo. */
#define FAD_SHOW_MS 1500u                               /* LEVEL: how long a track's level stands after the last touch */
#define FAD_PAIR_MS 100u                                /* two fingers never leave at once: so long after the first of a pair is up, the value waits for the other */
#define FAD_SLOW 0.25f                                  /* of the whole range a second: 4 s at the lightest */
#define FAD_FAST 2.0f                                   /* .. and 0.5 s at full pressure */
fader g_fad[FD_NT];
static uint32_t g_fad_n, g_fad_show[FD_NT];             /* presses so far, so that of two pads the later is known; until when a track's level stands */

/* the page the pad faders are for: TRACK's is the value its last touched knob turns (the owner, docs/M0-AUDIT.md 223) */
int c_fad_pg(void) { return C.spg == SP_TRACK ? SP_LEVEL + (C.tpar & 3) : C.spg; }
int c_fad_any(void) { int i, any = 0; for (i = 0; i < FD_NT; i++) any |= g_fad[i].down != 0; return any; }      /* a column's fader is held (599) */
int c_fad_level(int t) { return c_fad_pg() == SP_LEVEL && (g_fad[t].down || (C.spg == SP_LEVEL && C.touch[t]) || C.now < g_fad_show[t]); }

static void fad_end(int t, int words)                   /* a column let go */
{
    fader *f = &g_fad[t];
    int dv, id;
    char num[16], unit[8], sp[64];
    if (words && !f->dead && c_mcol(t, f->spg, &dv, &id)) {
        const fd_param *p = dev_param(dev_of(t, dv), id);
        par_text(p, dev_get(t, dv, p->id), num, unit, sp);
        if (DV_SMIX_S(dv) >= 0) say("%s %s", sx_name(DV_SMIX_S(dv)), sp);
        else say("Track %d %s", t + 1, sp);
    }
    f->down = 0;
    if (Q.rec)                                          /* as a knob let go: the value stands where it stood */
        rec_hand_off(-1);
}
void fad_down(int pad)
{
    const int t = pad % 8, r = pad / 8;
    fader *f = &g_fad[t];
    int dv, id;
    if (!c_mcol(t, c_fad_pg(), &dv, &id))                /* (an empty column of the second bank: nothing) */
        return;
    if (!f->down)
        f->began = f->dead = 0, f->spg = (uint8_t)c_fad_pg(), f->t = C.now;
    f->down |= (uint8_t)(1u << r), f->press[r] = 0, f->at[r] = ++g_fad_n, f->wait = 0;
    g_fad_show[t] = C.now + FAD_SHOW_MS;
    if (c_mixbank()) {                                  /* the second bank: the strip is the chosen one */
        if (C.spg == SP_TRACK && t != C.strk)
            say("%s, %s", sx_name(t), (const char *[]){ "level", "pan", "send A", "send B" }[C.tpar & 3]);
        C.strk = t;
        return;
    }
    if (C.spg == SP_TRACK && t != C.trk)                /* TRACK: the target track moves, and is said with its value (docs/mockups/move-screen 30) */
        say("Track %d, %s", t + 1, (const char *[]){ "level", "pan", "send A", "send B" }[C.tpar & 3]);
    mix_choose(t);
}
int fad_up(int pad)                              /* 1: it was held as a fader */
{
    const int t = pad % 8;
    fader *f = &g_fad[t];
    if (!(f->down >> (pad / 8) & 1))
        return 0;
    if (f->down == 1u << (pad / 8))
        fad_end(t, 1);
    else
        f->down &= (uint8_t)~(1u << (pad / 8)), f->wait = C.now + FAD_PAIR_MS;
    return 1;
}
static float fad_target(const fader *f, int *press)     /* where the pads held want the value, 0..1; how hard, 0..127 */
{
    static const float ONE[4] = { 0, 1 / 3.0f, 2 / 3.0f, 1 }, PAN1[4] = { 0, 0.25f, 0.75f, 1 }, PAN2[3] = { 0.125f, 0.5f, 0.875f };
    int i, top = -1, by = -1;
    for (i = 0; i < 4; i++)
        if ((f->down >> i & 1) && (top < 0 || f->at[i] > f->at[top]))
            top = i;
    for (i = top - 1; i <= top + 1; i += 2)             /* the pad beside the last one pressed, the later if both are held */
        if (i >= 0 && i < 4 && (f->down >> i & 1) && (by < 0 || f->at[i] > f->at[by]))
            by = i;
    *press = f->press[top];
    if (by < 0)
        return f->spg == SP_PAN ? PAN1[top] : ONE[top];
    if (f->press[by] > *press)
        *press = f->press[by];
    i = by < top ? by : top;
    return f->spg == SP_PAN ? PAN2[i] : 0.25f * (float)(i + 1);
}
void fad_tick(void)
{
    const int on = c_fad();
    int t;
    for (t = 0; t < FD_NT; t++) {
        fader *f = &g_fad[t];
        int dv = DV_MIX, id = MX_LEVEL + f->spg - SP_LEVEL;
        const uint32_t ms = C.now - f->t;
        const int into = Q.rec && Q.playing ? Q.tr[t].clip : -1;
        float v, to, by;
        int press;
        if (f->down || (on && C.spg == SP_LEVEL && C.touch[t]))
            g_fad_show[t] = C.now + FAD_SHOW_MS;
        if (!f->down)
            continue;
        if (!on || c_fad_pg() != f->spg || !c_mcol(t, f->spg, &dv, &id)) {     /* the page it was pressed on is left, or the bank: so is the pad */
            fad_end(t, 0);
            continue;
        }
        if (ms < 10)                                    /* (a hundred times a second is enough) */
            continue;
        f->t = C.now;
        if (f->dead || C.now < f->wait)
            continue;
        to = fad_target(f, &press), v = dev_get(t, dv, id);
        by = (FAD_SLOW + (FAD_FAST - FAD_SLOW) * (float)press / 127.0f) * (float)(ms > 100 ? 100 : ms) / 1000.0f;
        if (v == to)
            continue;
        v = fabsf(to - v) <= by ? to : v + (to > v ? by : -by);
        if (!f->began || into != f->into)               /* (Record on, or its clip begun, while the pad is held: the clip is kept too) */
            f->into = into, keep(SP_NAME[f->spg]);
        if (param(DV_SMIX_S(dv) >= 0 ? C.trk : t, dv, id, v, -1))
            f->began = 1;
        else if (dv == DV_MIX) {                                          /* a macro holds it: said once */
            fd_target g = { t, DV_MIX, dev_of(t, DV_MIX), &dev_of(t, DV_MIX)->par[id], 0 };
            f->dead = 1, g_heldby = t == C.trk ? c_mac_held(&g) : -1, g_heldby_t = t;
            refused();
            g_heldby = -1;
        }
        g_keep = 0;
    }
}

/* The steps under a track's column, on those pages and in Session Mode: S1, the left, mutes and solos; S2, the right,
 * arms, or with the stop mode on stops the track. A quick click does it, as it is let go. S1's first click does not wait
 * for a second: the second takes its mute back and solos; a track that was muted is unmuted and soloed */
static int g_s1 = -1;                                   /* S1's last click: its track, and when it was pressed */
static uint32_t g_s1_t;
static void mix_s1(int t, uint32_t pressed)
{
    const int twice = g_s1 == t && pressed - g_s1_t < FD_DOUBLE_MS;
    g_s1 = twice ? -1 : t, g_s1_t = pressed;
    if (!twice || P.t[t].mute || P.t[t].solo)           /* (the second click on a track that was muted: it stays unmuted, to be heard solo: docs/M0-AUDIT.md 211) */
        cmd(FC_TRACK_MUTE, t, -1, !P.t[t].mute, 0, 0, 0);
    if (twice) {
        cmd(FC_TRACK_SOLO, t, -1, !P.t[t].solo, 0, 0, 0);
        say(P.t[t].solo ? "Track %d solo" : "Track %d solo off", t + 1);
    } else
        say(P.t[t].mute ? "Track %d muted" : "Track %d unmuted", t + 1);
}
static void mix_s2(int t)
{
    if (C.stopm) {
        if (Q.tr[t].clip >= 0 || Q.tr[t].queued >= 0) {
            cmd(FC_LAUNCH, t, -1, 2, 0, 0, 0);
            say("Track %d stops", t + 1);
        }
    } else if (t == C.trk)                              /* (docs/mockups/arm/NOTES.md, and the owner's answer of docs/M0-AUDIT.md 185) */
        say("Track %d is the chosen track, so it is always armed", t + 1);
    else {
        const int on = !(P.arm >> t & 1);
        if (cmd(FC_TRACK_ARM, t, -1, on, 0, 0, 0))
            say(on ? "Track %d armed" : "Track %d disarmed", t + 1);
    }
}
/* The columns are the returns and the master (a mixer's second bank, or Session Mode among the returns): their S1 and S2 are
 * theirs, as a track's are its own: S1 the mute (the master has none), twice a solo (none: said), S2 the arm (none: said), or
 * with the stop mode on its clip stopped. The five empty columns do nothing. Nothing reaches a hidden track (BETA-18-REVIEW A7, 289) */
int c_cols_sx(void) { return c_mixbank() || c_ssview(); }
static void sx_s1(int s, uint32_t pressed)
{
    static int last = -1;
    static uint32_t at;
    const int twice = pressed && last == s && pressed - at < FD_DOUBLE_MS;     /* (Mute held + S1, pressed 0: never a double click) */
    last = twice || !pressed ? -1 : s, at = pressed;
    if (s == 2 && twice) {                              /* (the master's S1 twice: a track's solo; it has none: 301) */
        toast("MASTER", "NO SOLO");
        say("The master has no solo");
        return;
    }
    if (s == 2) {
        toast("NO MUTE", "ON THE MASTER");
        say("NO MUTE ON THE MASTER. It is what is heard");
        return;
    }
    if (cmd(FC_STRIP_FX, -1, -1, s, 4, 0, (P.rmute >> s & 1) ? 0.0f : 1.0f) && !twice)
        say("%s %s", sx_name(s), (P.rmute >> s & 1) ? "muted" : "unmuted");
    if (twice) {                                        /* (its mute taken back, as a track's second click takes it back) */
        toast(s ? "RETURN B" : "RETURN A", "NO SOLO");
        say("%s has no solo", sx_name(s));
    }
}
static void sx_s2(int s)
{
    if (C.stopm) {
        if (Q.sx[s].clip >= 0 || Q.sx[s].queued >= 0) {
            cmd(FC_LAUNCH, FD_NT + s, -1, 2, 0, 0, 0);
            say("%s stops", sx_name(s));
        }
        return;
    }
    toast(s == 2 ? "MASTER" : s ? "RETURN B" : "RETURN A", "NO ARM");
    if (s == 2) say("The master has no arm");           /* (the design session's words, 301) */
    else say("%s has no arm", sx_name(s));
}
void mix_step_down(int i)
{
    btn *b = &g_ms[i];
    if (C.mute.down && !(i & 1)) {                      /* Mute held: that column's mute, as ever (a return's where the columns are theirs, 289) */
        C.mute.used = 1;
        if (!c_cols_sx())
            track_mute(i / 2, 0);
        else if (i / 2 < 3)
            sx_s1(i / 2, 0);
        return;
    }
    b->down = 1, b->held = b->used = 0, b->t = C.now;
}
int mix_step_up(int i)                           /* 1: it was held as one of these */
{
    btn *b = &g_ms[i];
    if (!b->down)
        return 0;
    b->down = 0;
    if (c_mix_steps() && !b->used && C.now - b->t < FD_HOLD_MS && !C.ov) {     /* (a list open: let go with no click, as a clip's step is: 440) */
        if (c_cols_sx()) {                              /* the second bank, or Session Mode among the returns: the columns' own (34 C; 289) */
            if (i / 2 < 3 && !(i & 1)) sx_s1(i / 2, b->t);
            else if (i / 2 < 3) sx_s2(i / 2);
        } else if (i & 1) mix_s2(i / 2);
        else mix_s1(i / 2, b->t);
    }
    return 1;
}

/* ------------------------------------------------------------------ Session Mode (8) */
int lo_has(int lo, int c);
int lo_clip(int lo);
int lo_plays(int lo, int c);
/* the scene's lights ask what its button launches and stops (310): every lane owner, the returns' and the master's clips with the tracks'
 * (BETA-18-REVIEW-3 V3, docs/M0-AUDIT.md 331). Playing: a clip of the row plays and nothing of another row does; a head on an empty clip
 * plays nothing (324) */
int c_arr_plays(int lo, int c) { return Q.playing && c >= 0 && (P.afol >> lo & 1) && lo_clip(lo) == c; }
int c_scene_playing(int scene)                          /* (in their sessions: the arranger playing the same clips is no scene, 566) */
{
    int lo, any = 0;
    if (!Q.playing)
        return 0;
    for (lo = 0; lo < FD_NT + 3; lo++) {
        if (lo_plays(lo, scene) && !c_arr_plays(lo, scene))
            any = 1;
        else if (lo_plays(lo, lo_clip(lo)))
            return 0;
    }
    return any;
}
int c_scene_has(int scene)                              /* the row holds a clip: a track's, a return's or the master's */
{
    int lo;
    for (lo = 0; lo < FD_NT + 3; lo++)
        if (lo_has(lo, scene))
            return 1;
    return 0;
}

static void scene_launch(int sc)                        /* every lane owner's clip of the row: the tracks', then the returns' and the master's, as the engine's scene (230; BETA-18-REVIEW-2 S5, docs/M0-AUDIT.md 310) */
{
    int lo, any = 0;
    for (lo = 0; lo < FD_NT + 3; lo++) {
        const int used = lo_has(lo, sc);
        any |= used;
        cmd(FC_LAUNCH, lo, used ? sc : -1, 2, 0, 0, 0); /* a clip launched is the track's chosen one (a strip's by the track's launch on its address, 275) */
    }
    say(any ? "Scene %d queued" : "Scene %d: all clips stop", sc + 1);
}

/* a clip copied, cut or pasted (docs/BETA19-SPEC.md 2): shown as "CLIP n" over what was done, and said */
static void clip_said(int sc, const char *did, const char *says)
{
    char a[16];
    snprintf(a, sizeof a, "CLIP %d", sc + 1);
    toast(a, did);
    say("Clip %d %s", sc + 1, says);
}
static int clip_paste(int t, int sc)                    /* the engine's held clip onto slot sc: one step of undo; its refusals said as any are */
{
    keep("PASTE CLIP");
    if (!clipx(FC_CLIP_PUT, t, sc, 0, 0, 0, 0))
        return 0;
    if (R.result > 0) {                                 /* locks whose kind of device this track has not (261) */
        char a[24], b[24];
        snprintf(a, sizeof a, "CLIP %d PASTED", sc + 1);
        snprintf(b, sizeof b, "%d LOCK%s DROPPED", (int)R.result, R.result == 1 ? "" : "S");
        toast(a, b);
        say("Clip pasted to slot %d, %d lock%s dropped", sc + 1, (int)R.result, R.result == 1 ? "" : "s");
    } else {
        char a[16];
        snprintf(a, sizeof a, "CLIP %d", sc + 1);
        toast(a, "PASTED");
        say("Clip pasted to slot %d", sc + 1);
    }
    return 1;
}
static int16_t g_sess_held[32];                         /* a session pad held on a clip it launched: one more than its track * 16 + clip; its release is the clip's (a GATE's stops it) */
int lo_has(int lo, int c);
void session_pad(int pad, int vel)
{
    const int col = pad % 8, sc = C.scene_top + 3 - pad / 8, sx = c_ssview();
    const int t = sx ? FD_NT + col : col;               /* the lane owner the pad is a clip of: among the returns the first three columns are theirs (34 E), by the track's code on FD_NT + s (275) */
    const fd_play *pl = sx ? &Q.sx[col % 3] : &Q.tr[col];
    char who[16];
    (void)vel;
    if (sx && col > 2)
        return;
    if (sx)
        snprintf(who, sizeof who, "%s", sx_name(col));
    else
        snprintf(who, sizeof who, "Track %d", col + 1);
    if (C.copy.down) {                                  /* Copy held: a clip copied as it is now, or the held one pasted onto an empty slot (docs/BETA19-SPEC.md 2) */
        if (lo_has(t, sc)) {
            if (cmd(FC_CLIP_HOLD, t, sc, 0, 0, 0, 0)) {
                C.ccb_has = 1, C.ccb_t = t, C.ccb_c = sc, C.ccb_hold = 1, C.ccb_wait = 0, cb_unarm();
                clip_said(sc, "COPIED", "copied");
            }
        } else if (clip_paste(t, sc))
            C.ccb_hold = 0;                             /* (pasted in this hold: nothing is left to wait for once Copy is let go, 599) */
        return;
    }
    if (C.del.down) {                                   /* Delete held: a clip cut, one step of undo; after a cut in this hold, an empty slot pastes it */
        if (lo_has(t, sc)) {
            const int played = pl->clip == sc;
            if (t < FD_NT && q_rec_clip(t) == sc) {     /* (being recorded into: the engine says so, and what was copied before stays copied, the track playing on: 599) */
                clipx(FC_CLIP_OP, t, sc, 0, 0, 0, 0);
                return;
            }
            if (!cmd(FC_CLIP_HOLD, t, sc, 0, 0, 0, 0))
                return;
            C.ccb_has = 1, C.ccb_t = t, C.ccb_c = sc, C.ccb_wait = 0, C.ccb_cut = 1;
            keep("CUT CLIP");
            if (clipx(FC_CLIP_OP, t, sc, 0, 0, 0, 0)) {
                if (played)
                    cmd(FC_LAUNCH, t, -1, 7, 0, 0, 0);  /* (stopped at once) */
                clip_said(sc, "CUT", "cut");
            }
        } else if (C.ccb_cut)
            clip_paste(t, sc);
        return;
    }
    if (C.ccb_wait && !c_shift() && !lo_has(t, sc)) {   /* Copy let go after copying: the next plain press on an empty slot pastes there, and the wait ends */
        if (clip_paste(t, sc))
            C.ccb_wait = 0;
        return;
    }
    if (sx)
        C.strk = col;
    else
        C.trk = col, C.bank = col / 4;
    if (c_shift()) {
        if (dbl(&C.last_shpad_click, &C.t_shpad_click, pad)) {     /* a double click: its track, in Note Mode (docs/mockups/move-screen 20); a return's among the returns */
            C.mode = MODE_NOTE, C.mixer = 0, C.mix_from = 0, C.tset = 0, C.loop.down = 0;
            if (!sx)
                track_select(col);
            return;
        }
        cmd(FC_LAUNCH, t, sc, 4, 0, 0, 0);              /* chosen, and nothing launched */
        say("%s clip %d selected", who, sc + 1);
        return;
    }
    if (C.stopm && Q.playing && pl->clip == sc) {       /* the stop mode: a playing clip's track stops, whatever the clip's MODE */
        cmd(FC_LAUNCH, t, -1, 2, 0, 0, 0);
        say("%s stops", who);
        return;
    }
    if (!lo_has(t, sc)) {                               /* an empty slot: selected, and the track stops */
        cmd(FC_LAUNCH, t, sc, 4, 0, 0, 0);
        cmd(FC_LAUNCH, t, -1, 2, 0, 0, 0);
        say("%s stops", who);
        return;
    }
    {                                                   /* a press of the clip: what it does is its MODE (docs/mockups/session/NOTES.md 2) */
        const int was = pl->clip == sc && pl->queued == -1 && Q.playing;
        if (pad >= 0 && pad < 32)
            g_sess_held[pad] = (int16_t)(t * 16 + sc + 1);
        if (dbl(&C.last_pad_click, &C.t_pad_click, pad)) {      /* the same thing sooner: launched now */
            cmd(FC_LAUNCH, t, sc, 3 | 8, 0, 0, 0);
            if (pl->queued == -2)
                say("%s stops", who);
            else
                say("Clip %d now", sc + 1);
        } else {
            cmd(FC_LAUNCH, t, sc, 2 | 8, 0, 0, 0);
            if (was && pl->queued == -2)
                say("%s stops", who);
            else
                say(Q.playing ? "Clip %d queued" : "Clip %d", sc + 1);
        }
    }
}
void session_pad_up(int pad)
{
    if (pad < 0 || pad >= 32 || !g_sess_held[pad])
        return;
    cmd(FC_LAUNCH, (g_sess_held[pad] - 1) / 16, (g_sess_held[pad] - 1) % 16, 2 | 16, 0, 0, 0);
    g_sess_held[pad] = 0;
}

void session_track_btn(int row)
{
    const int sc = C.scene_top + row;
    char a[16];
    if (sc >= FD_NC)
        return;
    snprintf(a, sizeof a, "SCENE %d", sc + 1);
    if (C.copy.down) {                                  /* Copy + a track's button: that scene copied; a second one, with Copy still held: put there (docs/DESIGN.md 11; docs/mockups/move-screen 5) */
        C.copy.used = 1;
        if (!C.scb || C.scb == sc + 1) {
            if (!cmd(FC_SCENE_OP, -1, -1, sc, 0, 0, 0)) { refused(); return; }
            C.scb = sc + 1, cb_unarm();
            msg(a, "COPIED");
        } else if (cmd(FC_SCENE_OP, -1, -1, sc, 1, 0, 0)) {
            toast("PASTED TO", a);
            say("SCENE %d PASTED TO %s", C.scb, a);
        } else
            refused();
        return;
    }
    if (C.del.down) {                                   /* Delete + a track's button: that scene out, the ones below up one */
        C.del.used = 1;
        if (cmd(FC_SCENE_OP, -1, -1, sc, 3, 0, 0)) msg(a, "DELETED");
        else refused();
        return;
    }
    if (dbl(&C.last_trk_click, &C.t_trk_click, row)) {  /* a double click: every clip stops */
        cmd(FC_STOP_ALL, -1, -1, 0, 0, 0, 0);
        msg("ALL CLIPS", "STOP");
        return;
    }
    if (C.stopm && Q.playing) {                         /* the stop mode: the scene's playing clips stop; with none, it is launched */
        int lo, any = 0;
        for (lo = 0; lo < FD_NT + 3; lo++)             /* (the returns' and the master's too: 310) */
            if (lo_plays(lo, sc))                      /* (only a clip with something in it: U1, 324) */
                any = 1, cmd(FC_LAUNCH, lo, -1, 2, 0, 0, 0);
        if (any) {
            say("Scene %d stops", sc + 1);
            return;
        }
    }
    scene_launch(sc);
}
