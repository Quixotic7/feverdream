/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* The control layer: surface events in, commands and the focus record out (docs/ARCHITECTURE.md 6). It reads the
 * project and the sequencer and writes neither: every change is a command, the one a page sends for the same change
 * (docs/M0-AUDIT.md 33). The gestures are those of docs/DESIGN.md; section numbers in the comments are that document's.
 *
 * The press rules (1.1) are kept in one place each: a control with a hold or a double click records its press
 * (btn) and acts at its release, at the hold window's end (c_tick) or at its second press; a combination made
 * while it is down counts at once and cancels its click (btn.used). */
#include "ctl_int.h"

/* A gesture refused because its clip is being recorded into (the engine's REC_BUSY: only a page's REC_CLIP makes it) says that once and nothing of
 * success, and shows none (docs/M0-AUDIT.md 465, narrowed by 470). Within one event of c_midi (the Move's surface, and what the FM-1 forwards):
 * after `refused` has said a REC_BUSY refusal, every later word and picture of that event is held back; a knob says it at most once a second.
 * Any other refusal is said and followed as at 3d12b29 */
int g_ev, g_hush, g_enc_now = -1;
static uint32_t g_enc_busy_at[32];                      /* when a knob last said a REC_BUSY refusal (16 and up: the FM-1's own knobs, 477) */
static uint32_t g_enc_busy_had;                         /* .. a bit a knob: it has said one */

fd_ctl C;

fd_track *T(void) { return &P.t[C.trk]; }
const fd_track *LT(void)                         /* the lane owner as a track: the chosen track, or for a strip a plain synth's (no pads, no kit: 255) */
{
    static fd_track none;
    static int ready;
    if (C.trk >= 0 && c_lo() < FD_NT)
        return T();
    if (!ready)
        m_track_init(&none, 0, TY_SYNTH), ready = 1;
    return &none;
}
/* The lane owner (255): whose clip the steps, Loop and the step keys work on. Among the strips, or on a strip's mixer
 * page, the strip's, at FD_NT + s, as the engine takes it; else the chosen track's. The track's code goes through these,
 * so a strip's clip is worked by the same code as a track's */
int c_ssview(void);
int c_lo(void) { const int s = c_sx_strip(); return s >= 0 ? FD_NT + s : c_ssview() ? FD_NT + C.strk % 3 : C.trk; }     /* (in Session Mode too, on a strip's page: its steps are its clip's, 236; 256; Session Mode among the returns: the chosen return, whose clips the columns show, BETA-18-REVIEW A7, 289) */
/* where a refusal on the lane owner says it is: "ON A RETURN", "ON THE MASTER" (the owner's words: never "strip"; 260) */
const char *c_lo_on(void) { const int lo = c_lo(); return lo >= FD_NT + 2 ? "ON THE MASTER" : "ON A RETURN"; }
int c_lo_sel(int lo) { return lo >= FD_NT ? P.ssel[(lo - FD_NT) % 3] % FD_NCA : c_oclip(lo) >= 0 ? c_oclip(lo) : P.t[lo].clip_sel; }     /* (a track's own clip open from the arranger: 622) */     /* (a strip's timeline-only clip chosen on the page: 519) */
fd_clip *c_trk_clip(void) { return &T()->clip[c_lo_sel(C.trk) % FD_NCA]; }
fd_clip *c_clip(void) { const int lo = c_lo(); return lo >= FD_NT ? &P.sclip[lo - FD_NT][c_lo_sel(lo)] : c_trk_clip(); }
int c_shift(void) { return C.shift.down || C.shift_latch || C.toggle.down; }
/* Does that slot hold a clip? One with something in it: notes, locks, a polygon's notes or a sound. A slot only marked
 * as in use (it was chosen once, or emptied) is an empty slot, as the page shows it (docs/M0-AUDIT.md 49) */
int c_clip_full(int t, int c) { return P.t[t].clip[c].used && !m_clip_empty(&P.t[t].clip[c]); }
int c_clip_has(int t, int c) { return c_clip_full(t, c) || (P.t[t].clip[c].used && P.t[t].clip[c].name[0]); }      /* (a clip made and empty has its name, which is what tells it from an
                                                                                                                empty slot, as on the page: the owner, 570) */
int c_loop_mode(void) { return C.mode == MODE_NOTE && (C.loop_latch || (C.loop.down && !Q.fill)); }
const char *const SP_NAME[SP_N] = { "SESSION", "TRACK", "LEVEL", "PAN", "SEND A", "SEND B", "RETURN A", "RETURN B", "MASTER" };
const char *const RET_NAME[3] = { "DELAY", "REVERB", "CHORUS" };

/* The belt (6): what the wheel walks at the chain. It is worked out from the project each time, so an effect a page
 * added is on it at once. PADS is not on it: Shift + Step 8 */
int c_chain(int t, int out[NCHAIN])
{
    const int nfx = m_insert_n(&P.t[t]), nm = m_mfx_n(&P.t[t]);
    int n = 0, s;
    if (P.t[t].type != TY_EMPTY)                        /* its macros, in front of all (docs/mockups/move-screen 15) */
        out[n++] = DV_MACS;
    out[n++] = DV_SEQ;
    if (P.t[t].type != TY_AUDIO) {                      /* its MIDI effects, which a note passes before the sound, and their + (docs/DEVICES-PLAN.md 1.1.1) */
        for (s = 0; s < nm; s++)
            out[n++] = DV_MFX1 + s;
        if (nm < FD_NMFX)
            out[n++] = DV_MADD;
    }
    out[n++] = DV_SOUND;
    for (s = 0; s < nfx; s++)
        out[n++] = DV_OF_SLOT(s);
    if (nfx < FD_NINS)
        out[n++] = DV_ADD;                              /* the +: while there is room for one more */
    out[n++] = DV_MIX;
    if (P.t[t].type != TY_EMPTY) {                      /* past MIX, its modulators and their + (docs/DEVICES-PLAN.md 1.2.2) */
        const int nmo = m_mod_n(&P.t[t]);
        for (s = 0; s < nmo; s++)
            out[n++] = DV_MOD1 + s;
        if (nmo < FD_NMOD)
            out[n++] = DV_MODADD;
    }
    return n;
}
const char *addi_name(int e) { return e == ADDI_KIT ? "KIT" : e == ADDI_SMP ? "SAMPLER" : e == ADDI_AUDIO ? "AUDIO" : dev_engine(e)->name; }
static const fd_dev ADD_DEV = { "ADD EFFECT", "Add an effect", 0, 0, 0, 0, 0 };
static const fd_dev MADD_DEV = { "ADD MIDI FX", "Add a MIDI effect", 0, 0, 0, 0, 0 };
static const fd_dev MODADD_DEV = { "ADD MOD", "Add a modulator", 0, 0, 0, 0, 0 };
/* a preset's place (as the engine counts them, core.h FD_PLACE_MFX): the device there on the chosen track */
const fd_dev *place_dev(int place)
{
    if (C.fx_sx && place >= 0 && place < FD_PLACE_MFX)  /* (the effects' list opened on a strip's effect: the strip's, 264) */
        return dev_insert(m_sx_kind(&P, C.fx_sx - 1, place & (FD_NINS - 1)));
    return place < 0 ? dev_of(C.trk, DV_SOUND) : place >= FD_PLACE_MOD ? dev_mod(P.t[C.trk].mod[(place - FD_PLACE_MOD) & (FD_NMOD - 1)]) : place >= FD_PLACE_MFX ? dev_mfx(P.t[C.trk].mfx[(place - FD_PLACE_MFX) & (FD_NMFX - 1)]) : dev_insert(P.t[C.trk].ins[place & (FD_NINS - 1)]);
}

/* A track's sequencer as the wheel finds it at SEQ. STEP's is the engine's own table: the steps' values and the
 * clip's. TUMBLE's is its shape, four values that are the sequencer's own. A kit's LANES has STEP's pages and one
 * more, LANE: the length, speed and direction of the chosen pad's lane, which are the clip's (cmd.def, LANE_SET). That
 * page's values are described here, since they are no device's */
int c_tumbling(int t) { return P.t[t].seq == SQ_TUMBLE && P.t[t].type != TY_AUDIO; }
/* an ARP's front (docs/DEVICES-PLAN.md 2.1): its sixteen steps on the step buttons; a step held, the wheel is its kind
 * and knob 1 its semitones */
const char *const C_ARP_KIND[14] = { "AS PLAYED", "REST", "TIE", "REPEAT", "LO -OCT", "HI +OCT", "PWR CHORD", "CHORD",
    "NOTE 1", "NOTE 2", "NOTE 3", "NOTE 4", "NOTE 5", "NOTE 6" };
const char *const ARP_SAY[14] = { "as played", "rest", "tie", "repeat", "low, an octave down", "high, an octave up", "power chord",
    "chord", "note 1", "note 2", "note 3", "note 4", "note 5", "note 6" };
int c_mfx_front(int t, int kind)
{
    const int s = DV_MFX_SLOT(C.dev[t]);
    return !LO_STRIP() && s >= 0 && C.indev[t] && C.page[t][C.dev[t]] < 0 && P.t[t].mfx[s] == kind && C.mode == MODE_NOTE && !C.trig_view && !C.pads_view && !C.mixer;
}
int c_arp_front(int t) { return c_mfx_front(t, MZ_ARP); }
/* the chord a HARMONOSCOPE at place sl shows (docs/HARMONOSCOPE.md): the one HISTORY points back to, or the one now
 * (HOLD: the last one); its pitches into p (8 at most). 0: none shown */
int c_hs_chord(int t, int sl, hs_chord *c, uint8_t *p, int *np)
{
    uint8_t v[FD_ZVIEW];
    const float *pv = P.t[t].mfxp[sl];
    const int back = (int)lroundf(pv[3]), fixed = pv[2] >= 0.5f;
    int i, key = 0;
    *np = 0;
    if (z_view(t, sl, v) == 0 || v[0] != 'H')
        return 0;
    if (back > 0 && back < v[11]) {
        int b;
        key = v[12 + 2 * back] | v[13 + 2 * back] << 8, b = key >> 12 & 15;
        hs_name(key & 0xfff, b, P.root, P.scale, fixed, c);
        for (i = 0; i < c->n && i < 8; i++)
            p[i] = (uint8_t)(48 + b + (c->pc[i] - b + 12) % 12), (*np)++;
        return c->ok;
    }
    if (!(v[1] & 1))
        return 0;
    for (i = 0; i < v[2] && i < 8; i++)
        p[i] = v[3 + i], key |= 1 << (v[3 + i] % 12), (*np)++;
    hs_name(key, v[3] % 12, P.root, P.scale, fixed, c);
    return c->ok;
}
/* EVIL GENIUS's OWN (docs/DEVICES-PLAN.md 5.5): on a PAL page whose WAVE is OWN, the sixteen steps are its steps; a
 * step held, the wheel is its value, knob 1 LENGTH and knob 2 LOOP */
int c_ev_own(int t)
{
    const fd_track *k = &P.t[t];
    const int pg = C.page[t][DV_SOUND];
    if (LO_STRIP() || k->type != TY_SYNTH || k->engine != EN_EVIL || !C.indev[t] || C.dev[t] != DV_SOUND || pg < 0 || pg > 2 || C.mode != MODE_NOTE
        || C.trig_view || C.pads_view || C.mixer || C.ov)
        return -1;
    return (int)lroundf(k->synth[EV_PAL(pg, EVP_WAVE)]) == EVW_OWN ? pg : -1;
}
/* QUARTET's ARP / SEQ page with MODE at REC (docs/DEVICES-PLAN.md 9.17, the lead's answer): the step buttons leave
 * the clip, as for an ARP's front; 14 is REST, 15 TIE, 16 RATCHET, the rest dark and doing nothing. The pads go on
 * playing notes, which is how steps are put in */
int c_qt_seqi(int t)
{
    const float *v = P.t[t].synth;
    return (((int)lroundf(v[QT_AOCT]) - 1) % 3 + 3) % 3 * 4 + (((int)lroundf(v[QT_ASEQ]) - 1) % 4 + 4) % 4;
}
int c_qt_rec(int t)
{
    const fd_track *k = &P.t[t];
    const fd_dev *d = dev_engine(EN_QUARTET);
    const int pg = C.page[t][DV_SOUND];
    if (LO_STRIP() || k->type != TY_SYNTH || k->engine != EN_QUARTET || !C.indev[t] || C.dev[t] != DV_SOUND || C.mode != MODE_NOTE || C.trig_view || C.pads_view || C.mixer || C.ov)
        return 0;
    return d && pg >= 0 && pg < d->npage && !strcmp(d->page[pg].name, "ARP SEQ") && (int)lroundf(k->synth[QT_AMODE]) == QA_REC;
}
int cmdq(int op, int t, int c, int dv, int a, int b, int d, float v, const void *blob, int nblob);
void qt_rec_key(int t, int a)                    /* REST (1), TIE (2) or RATCHET (3) pressed: put in, and said with the step's number */
{
    static const char *const W[4] = { "", "Rest", "Tie", "Ratchet" };
    const fd_track *k = &P.t[t];
    const int si = c_qt_seqi(t), len = k->qfresh >> si & 1 ? 0 : k->qlen[si];
    if (a > 1 && !len) {
        say("Nothing to %s yet. Play a step first", a == 2 ? "tie" : "repeat");
        return;
    }
    if (a == 1 && len >= FD_QSTEP) {
        say("Sequence %d is full: %d steps", si % 4 + 1, FD_QSTEP);
        return;
    }
    const int rat = a == 3 ? QS_RAT(k->qs[si][len - 1].meta) % 4 + 1 : 0;   /* (what it is about to become: 1, 2, 3, 4, round again) */
    cmdq(FC_QT_SEQ, t, -1, -1, a, 0, 0, 0, 0, 0);
    if (a == 3)                                         /* with its count: "Ratchet 2, step 5" */
        say("Ratchet %d, step %d", rat, len);
    else
        say("%s, step %d", W[a], a == 1 ? len + 1 : len);
}
static int own_steps(int t);
/* a screen that has the steps in the clip's place, PULSE GATE's page with them: it wears the sign for it (docs/mockups/move-screen 13) */
int c_steps_own(int t) { return own_steps(t) || c_pgate(t) >= 0; }
static int own_steps(int t) { return c_qt_rec(t) || c_arp_front(t) || c_mfx_front(t, MZ_CROOT) || c_mfx_front(t, MZ_GRIII) || c_ev_own(t) >= 0; }     /* a front whose steps are its own, not the clip's */
int c_arp_held(void)                                    /* the arp's step held, or -1 (its own holds: not the clip's) */
{
    int i;
    for (i = 0; i < 16; i++)
        if (C.arp_down >> i & 1)
            return i;
    return -1;
}
int laning(int t) { return t < FD_NT && P.t[t].seq == SQ_LANES && P.t[t].type == TY_KIT; }     /* (a strip has no lanes of pads: 255) */
int c_laning(int t) { return laning(t); }
static const fd_dev *lanes_dev(void)
{
    static fd_param par[LN_NP];
    static fd_page page[3];
    static fd_dev dev;
    static char lens[FD_LANE_MAX + 1][6];
    static const char *len_names[FD_LANE_MAX + 1], *speed_names[FD_NSPEED + 1], *dir_names[DIR_N + 1];
    if (!dev.name) {
        const fd_dev *step = dev_of(0, DV_SEQ);
        int i;
        memcpy(par, step->par, sizeof(fd_param) * SQ_NP);
        for (i = 0; i <= FD_LANE_MAX; i++)
            snprintf(lens[i], sizeof lens[i], i ? "%d" : "CLIP", i), len_names[i] = lens[i];
        speed_names[0] = dir_names[0] = "CLIP";         /* the first choice of each: as the clip has it */
        for (i = 0; i < FD_NSPEED; i++)
            speed_names[i + 1] = FD_SPEED_NAME[i];
        for (i = 0; i < DIR_N; i++)
            dir_names[i + 1] = FD_DIR_NAME[i];
        par[LN_LEN] = (fd_param){ LN_LEN, "Lane Length", "LANE LEN", K_CHOICE, 0, FD_LANE_MAX, 0, 0, 0, PIC_LOOPLEN, 0, len_names };
        par[LN_SPEED] = (fd_param){ LN_SPEED, "Lane Speed", "LANE SPEED", K_CHOICE, 0, FD_NSPEED, 0, 0, 0, PIC_SPEED, 0, speed_names };
        par[LN_DIR] = (fd_param){ LN_DIR, "Lane Direction", "LANE DIR", K_CHOICE, 0, DIR_N, 0, 0, 0, PIC_DIR, 0, dir_names };
        page[0] = step->page[0], page[1] = step->page[1];
        page[2] = (fd_page){ "LANE", 3, { LN_LEN, LN_SPEED, LN_DIR } };
        dev = (fd_dev){ "LANES", "Lane sequencer", par, LN_NP, page, 3, 0 };
    }
    return &dev;
}
/* .. and where a track's notes have a shape: its pages and one more, BEND, after TRIG (docs/M0-AUDIT.md 809). It has no values of its
 * own, so the knobs, the lanes and the maps find none there: what they do on it is ctl_shape.c's. The page in a browser has SEQ as it was */
static const fd_dev *shape_dev(void)
{
    static fd_page page[3];
    static fd_dev dev;
    if (!dev.name) {
        const fd_dev *step = dev_of(0, DV_SEQ);
        page[0] = step->page[0], page[1] = (fd_page){ "BEND", 0, { 0 } }, page[2] = step->page[1];
        dev = *step, dev.page = page, dev.npage = 3;
    }
    return &dev;
}
static const fd_dev *fall_dev(void)                     /* .. and TUMBLE's: its own page, then BEND, for its strikes have the track's shape */
{
    static fd_page page[2];
    static fd_dev dev;
    if (!dev.name) {
        page[0] = dev_tumble()->page[0], page[1] = (fd_page){ "BEND", 0, { 0 } };
        dev = *dev_tumble(), dev.page = page, dev.npage = 2;
    }
    return &dev;
}
int c_tumble_dev(const fd_dev *d) { return d == dev_tumble() || d == fall_dev(); }
int c_nb_page(const fd_dev *d, int pg) { return pg == 1 && (d == shape_dev() || d == fall_dev()); }
static const fd_dev *seq_dev(int t)
{
    static const fd_dev *was[FD_NT];
    const fd_dev *d = c_tumbling(t) ? c_nb_has(t) ? fall_dev() : dev_tumble() : laning(t) ? lanes_dev() : c_nb_has(t) ? shape_dev() : dev_of(t, DV_SEQ);
    int *const pg = &C.page[t][DV_SEQ];
    if (was[t] && was[t] != d && *pg > 0 && (c_nb_page(was[t], 1) || c_nb_page(d, 1))) {     /* the track or its sequencer is another kind now: the page of that name, CLIP or BEND; one it has not is the first */
        const char *nm = was[t]->page[*pg < was[t]->npage ? *pg : was[t]->npage - 1].name;
        for (*pg = d->npage - 1; *pg > 0 && strcmp(d->page[*pg].name, nm); --*pg)
            ;
    }
    was[t] = d;
    return d;
}

/* A kit's sound as the wheel finds it: the chosen pad's device, a sampler or a drum synth, with one page more, PAD,
 * which is the pad's own strip (docs/M6-PLAN.md, stage 5). Its level and its pan are the device's own values. Its
 * sends, where it joins the track's effects and its choke group are the pad's routing (core/devices.c, STRIP), kept
 * with the pad whatever it holds: those four are numbered from KP here, their knobs' target is DV_STRIP, and they
 * reach the engine as a page's do, by the routing's own id */
/* A sampler's knobs go with its mode (docs/M0-AUDIT.md 70): where 1-SHOT has its fade in and its fade out, CLASSIC has
 * the envelope's attack and decay: the fourth and fifth knobs of MAIN, and the first two of SHAPE. pg: its three pages, a copy */
static void smp_pages(fd_page *pg, int classic)
{
    pg[0].ids[3] = pg[2].ids[0] = (uint8_t)(classic ? SM_ATT : SM_FIN);
    pg[0].ids[4] = pg[2].ids[1] = (uint8_t)(classic ? SM_DEC : SM_FOUT);
}
/* .. and its effect's two knobs are called what the kind of effect makes of them (docs/M0-AUDIT.md 79). par: a copy */
static void smp_fx_names(fd_param *par, const float *p)
{
    const int kind = (int)(p[SM_FX] + 0.5f), k = kind < 0 || kind >= SFX_N ? 0 : kind;
    par[SM_FXA].label = FD_SFX_AB[k][0], par[SM_FXA].name = FD_SFX_AB[k][2];
    par[SM_FXB].label = FD_SFX_AB[k][1], par[SM_FXB].name = FD_SFX_AB[k][3];
}
static const fd_dev *kit_dev(int t)
{
    static fd_param par[3][KP + PS_NP];                 /* the device's own values (a sampler has 31, one from outside up to 128) and the routing's nine */
    static fd_page page[3][FD_NSYNV / 8 + 2];
    static fd_dev dev[3];
    static int ext_eng = -1;                            /* which instrument from outside dev[2] was made for */
    const fd_slot *cur = &P.t[t].slot[m_cur_slot(&P.t[t])];    /* what the chosen pad's chosen layer holds (docs/M0-AUDIT.md 82) */
    const int drum = cur->src == SRC_EXT ? 2 : cur->src == SRC_DRUM;
    if (!dev[drum].name || (drum == 2 && ext_eng != cur->eng)) {
        const fd_dev *src = dev_of(t, DV_SOUND), *strip = r_type(DT_PADSTRIP)->dev;
        int i, n = src->npar > KP ? KP : src->npar;
        memcpy(par[drum], src->par, sizeof(fd_param) * (size_t)n);
        for (i = 0; i < strip->npar && n < KP + PS_NP; i++, n++)
            par[drum][n] = strip->par[i], par[drum][n].id = KP + strip->par[i].id;
        for (i = 0; i < src->npage && i < (drum == 2 ? FD_NSYNV / 8 : 5); i++)
            page[drum][i] = src->page[i];
        if (drum == 2)                                  /* (one from outside: its level and pan are its own business, among its values) */
            page[drum][i] = (fd_page){ "PAD", 5, { KP + PS_S1, KP + PS_S2, KP + PS_ENTRY, KP + PS_CHOKE, KP + PS_FX } }, ext_eng = cur->eng;
        else
            page[drum][i] = (fd_page){ "PAD", 7, { drum ? DR_LEVEL : SM_LEVEL, drum ? DR_PAN : SM_PAN, KP + PS_S1, KP + PS_S2, KP + PS_ENTRY, KP + PS_CHOKE, KP + PS_FX } };
        page[drum][i + 1] = (fd_page){ "LAYERS", 4, { KP + PS_MODE, KP + PS_MORPH, KP + PS_FADE, KP + PS_NOREP } };      /* how a hit is shared among the pad's layers */
        dev[drum] = *src;
        dev[drum].par = par[drum], dev[drum].npar = n, dev[drum].page = page[drum], dev[drum].npage = i + 2;
    }
    if (!drum)
        smp_pages(page[0], cur->p[SM_MODE] > 0.5f), smp_fx_names(par[0], cur->p);
    {   /* A sampler has a page more than a drum synth (docs/M0-AUDIT.md 69). When the pad chosen holds the other kind,
         * the page shown stays the pad's own or its layers' if it was that, and is never one the device has not */
        static uint8_t was[FD_NT];
        const int n = dev[drum].npage;
        if (was[t] && was[t] != n && C.page[t][DV_SOUND] == was[t] - 2)
            C.page[t][DV_SOUND] = n - 2;
        else if (was[t] && was[t] != n && (C.page[t][DV_SOUND] == was[t] - 1 || C.page[t][DV_SOUND] > n - 1))
            C.page[t][DV_SOUND] = n - 1;
        was[t] = (uint8_t)n;
    }
    return &dev[drum];
}
/* An audio track's sound as the wheel finds it: LOOP, with a front item as the sampler has, which is the sound the
 * chosen clip plays. A press there opens the browser, and the sound chosen goes into that clip */
static const fd_dev *loop_dev(int t)
{
    static fd_dev dev;
    if (!dev.name)
        dev = *dev_of(t, DV_SOUND), dev.front = 1;
    return &dev;
}
/* a sampler track's sound as the wheel finds it: the sampler, its knobs as its mode has them */
static const fd_dev *smp_dev(int t)
{
    static fd_page page[5];
    static fd_param par[SM_NP];
    static fd_dev dev;
    const fd_dev *src = dev_of(t, DV_SOUND);
    if (!dev.name && src->npage == 5 && src->npar == SM_NP) {
        memcpy(page, src->page, sizeof page), memcpy(par, src->par, sizeof par);
        dev = *src, dev.page = page, dev.par = par;
    }
    if (!dev.name)
        return src;
    smp_pages(page, P.t[t].slot[0].p[SM_MODE] > 0.5f), smp_fx_names(par, P.t[t].slot[0].p);
    return &dev;
}
/* ZONES as the wheel finds it: its own three pages, then ZONE (the chosen zone's keys, strengths, tune and level),
 * PLAY (how it plays, and its group's TRIGGER, XFADE and RELEASE FADE: docs/DEVICES-PLAN.md 4) and POINTS (where in
 * its sound it starts, ends and loops, as the page has them: review C8). A zone's numbers are
 * no device's values: each is set by ZONE, numbered from ZP (a zone's ZF_*) and ZPG (its group's ZG_*) here; their
 * knobs' target is DV_ZONE, and no step can lock them */
const char *zone_note(int n)
{
    static char NOTE[128][5];
    static const char *const NN[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    n &= 127;
    if (!NOTE[n][0])
        snprintf(NOTE[n], sizeof NOTE[n], "%s%d", NN[n % 12], n / 12 - 1);
    return NOTE[n];
}
static const fd_dev *zones_dev(int t)
{
    static const char *NOTES[128];
    static const char *const GRP[FD_NZGRP] = { "GROUP 1", "GROUP 2", "GROUP 3", "GROUP 4", "GROUP 5", "GROUP 6", "GROUP 7", "GROUP 8" };
    static const char *const WHEN[2] = { "ON PRESS", "ON RELEASE" };
    static const char *const OFFON[2] = { "OFF", "ON" };
    static fd_param par[ZN_NP + ZF_N + ZG_N];
    static fd_page page[6];
    static fd_dev dev;
    const fd_dev *src = dev_of(t, DV_SOUND);
    int i, n;
    (void)t;
    if (!dev.name) {
        for (i = 0; i < 128; i++)
            NOTES[i] = zone_note(i);
        memcpy(par, src->par, sizeof(fd_param) * src->npar);
        n = src->npar;
        par[n++] = (fd_param){ ZP + ZF_LO, "Lowest Key", "LOW KEY", K_CHOICE, 0, 127, 0, 0, 0, PIC_KEY, 0, NOTES };
        par[n++] = (fd_param){ ZP + ZF_HI, "Highest Key", "HIGH KEY", K_CHOICE, 0, 127, 0, 0, 0, PIC_KEY, 0, NOTES };
        par[n++] = (fd_param){ ZP + ZF_ROOT, "Root Key", "ROOT", K_CHOICE, 0, 127, 0, 0, 0, PIC_KEY, 0, NOTES };
        par[n++] = (fd_param){ ZP + ZF_VLO, "Lowest Velocity", "VEL LOW", K_INT, 1, 127, 0, 0, U_NUM, PIC_VEL, 0, 0 };
        par[n++] = (fd_param){ ZP + ZF_VHI, "Highest Velocity", "VEL HIGH", K_INT, 1, 127, 0, 0, U_NUM, PIC_VEL, 0, 0 };
        par[n++] = (fd_param){ ZP + ZF_GRP, "Group", "GROUP", K_CHOICE, 0, FD_NZGRP - 1, 0, 0, 0, PIC_LAYOUT, 0, GRP };
        par[n++] = (fd_param){ ZP + ZF_WHEN, "Plays", "PLAYS", K_CHOICE, 0, 1, 0, 0, 0, PIC_MODE, 0, WHEN };
        par[n++] = (fd_param){ ZP + ZF_LOOP, "Loop", "LOOP", K_CHOICE, 0, 1, 0, 0, 0, PIC_LOOPON, 0, OFFON };
        par[n++] = (fd_param){ ZP + ZF_TUNE, "Zone Tune", "ZONE TUNE", K_INT, -48, 48, 0, 0, U_SEMI, PIC_TUNE, 0, 0 };
        par[n++] = (fd_param){ ZP + ZF_LEVEL, "Zone Level", "ZONE LEVEL", K_INT, -60, 12, 0, 0, U_DBV, PIC_LEVEL, 0, 0 };
        par[n++] = (fd_param){ ZP + ZF_PAN, "Zone Pan", "ZONE PAN", K_CONT, -100, 100, 0.5f, CV_LIN, U_PAN, PIC_PAN, 0, 0 };
        par[n++] = (fd_param){ ZP + ZF_START, "Start", "START", K_CONT, 0, 100, 0, CV_LIN, U_PCT, PIC_FADEIN, 0, 0 };          /* (where in the sound: review C8, as the page has them) */
        par[n++] = (fd_param){ ZP + ZF_END, "End", "END", K_CONT, 0, 100, 1, CV_LIN, U_PCT, PIC_FADEOUT, 0, 0 };
        par[n++] = (fd_param){ ZP + ZF_LS, "Loop Start", "LOOP START", K_CONT, 0, 100, 0, CV_LIN, U_PCT, PIC_LOOPA, 0, 0 };
        par[n++] = (fd_param){ ZP + ZF_LE, "Loop End", "LOOP END", K_CONT, 0, 100, 1, CV_LIN, U_PCT, PIC_LOOPB, 0, 0 };
        par[n++] = (fd_param){ ZPG + ZG_TRIG, "Group Trigger", "TRIGGER", K_CHOICE, 0, ZT_N - 1, 0, 0, 0, PIC_FUNC, 0, FD_ZT_NAME };
        par[n++] = (fd_param){ ZPG + ZG_XFADE, "Velocity Crossfade", "XFADE", K_CONT, 0, 100, 0, CV_LIN, U_PCT, PIC_VEL, 0, 0 };
        par[n++] = (fd_param){ ZPG + ZG_RFADE, "Release Fade", "REL FADE", K_CONT, 0, 10000, 0, CV_LIN, U_MS, PIC_FADEOUT, 0, 0 };
        memcpy(page, src->page, sizeof(fd_page) * src->npage);
        page[src->npage] = (fd_page){ "ZONE", 8, { ZP + ZF_LO, ZP + ZF_HI, ZP + ZF_ROOT, ZP + ZF_TUNE, ZP + ZF_LEVEL, ZP + ZF_VLO, ZP + ZF_VHI, ZP + ZF_PAN } };
        page[src->npage + 1] = (fd_page){ "PLAY", 6, { ZP + ZF_GRP, ZP + ZF_WHEN, ZP + ZF_LOOP, ZPG + ZG_TRIG, ZPG + ZG_XFADE, ZPG + ZG_RFADE } };
        page[src->npage + 2] = (fd_page){ "POINTS", 4, { ZP + ZF_START, ZP + ZF_END, ZP + ZF_LS, ZP + ZF_LE } };
        dev = *src;
        dev.par = par, dev.npar = n, dev.page = page, dev.npage = src->npage + 3;
    }
    return &dev;
}
/* a zone's number as its knob holds it: K_CONT ones kept 0..1 */
float zone_get(int t, int id)
{
    const fd_track *k = &P.t[t];
    const int z = k->zsel;
    if (!k->nzone || z < 0 || z >= k->nzone)
        return 0;
    if (id >= ZPG) {
        const float *g = k->zgrp[(int)k->zone[z][ZF_GRP] & (FD_NZGRP - 1)];
        return id == ZPG + ZG_TRIG ? g[ZG_TRIG] : id == ZPG + ZG_XFADE ? g[ZG_XFADE] : g[ZG_RFADE] / 10.0f;
    }
    return id == ZP + ZF_PAN ? (k->zone[z][ZF_PAN] + 1) * 0.5f : k->zone[z][id - ZP];
}
int is_zones(int t) { return P.t[t].type == TY_SYNTH && P.t[t].engine == EN_ZONES; }
/* STRUM on the Move: its own pages and one more, SHAPE, to edit the chord's shape as the page's neck does (review E8):
 * a knob a string, its fret (X: left out, OPEN, 1 to 19), and SHAPE: YOURS while an edit is kept, FOUND to forget it.
 * Their ids are past STRUM's own (SHP); their target is DV_SHAPE, and no step can lock them */
static int is_strum(int t) { return P.t[t].type == TY_SYNTH && P.t[t].engine == EN_STRUM; }
static const fd_dev *strum_dev(int t)
{
    static const char *FRET[ST_FRETS + 2];
    static char ft[ST_FRETS + 2][4];
    static const char *const KEEP[2] = { "FOUND", "YOURS" };
    static const char *const NAME[ST_NS] = { "String 1 Fret", "String 2 Fret", "String 3 Fret", "String 4 Fret", "String 5 Fret", "String 6 Fret" };
    static const char *const LABEL[ST_NS] = { "STRING 1", "STRING 2", "STRING 3", "STRING 4", "STRING 5", "STRING 6" };
    static fd_param par[ST_NP + ST_NS + 1];
    static fd_page page[8];
    static fd_dev dev;
    const fd_dev *src = dev_of(t, DV_SOUND);
    int i, n;
    if (!dev.name) {
        for (i = 0; i < ST_FRETS + 2; i++)
            snprintf(ft[i], sizeof ft[i], "%d", i - 1), FRET[i] = ft[i];
        FRET[0] = "X", FRET[1] = "OPEN";
        memcpy(par, src->par, sizeof(fd_param) * src->npar);
        n = src->npar;
        for (i = 0; i < ST_NS; i++)
            par[n++] = (fd_param){ SHP + i, NAME[i], LABEL[i], K_CHOICE, 0, ST_FRETS + 1, 0, 0, 0, PIC_KEY, 0, FRET };
        par[n++] = (fd_param){ SHP_KEEP, "Shape", "SHAPE", K_CHOICE, 0, 1, 0, 0, 0, PIC_SCHORD, 0, KEEP };
        memcpy(page, src->page, sizeof(fd_page) * src->npage);
        page[src->npage] = (fd_page){ "SHAPE", 7, { SHP, SHP + 1, SHP + 2, SHP + 3, SHP + 4, SHP + 5, SHP_KEEP } };
        dev = *src;
        dev.par = par, dev.npar = n, dev.page = page, dev.npage = src->npage + 1;
    }
    return &dev;
}
/* CHORALROOT on the Move: its two pages and one more, PLAY, for the numbers its perform modes keep in its data (the
 * page's AMOUNT, SWING, PATTERN, ROTATE, HOLD and RETRIG; review G). Their ids are past its own: CRB + 8 x the place +
 * the number, its data's 2 + the number; their target is DV_CRP, and no step can lock them */
static const fd_dev *mfx_dev(int t, int dv)
{
    static fd_param par[FD_NMFX][40];
    static fd_page page[FD_NMFX][4];
    static fd_dev dev[FD_NMFX];
    static const char *const OFFON[2] = { "OFF", "ON" };
    const int s = DV_MFX_SLOT(dv);
    const fd_dev *src = dev_of(t, dv);
    int n;
    if (s < 0 || s >= FD_NMFX || P.t[t].mfx[s] != MZ_CROOT || !src || src->npar > 32 || src->npage > 3)
        return src;
    memcpy(par[s], src->par, sizeof(fd_param) * (size_t)src->npar);
    n = src->npar;
    par[s][n++] = (fd_param){ CRB + 8 * s + 0, "Slop Amount", "AMOUNT", K_INT, 0, 100, 30, 0, U_PCT, PIC_AMOUNT, 0, 0 };
    par[s][n++] = (fd_param){ CRB + 8 * s + 1, "Swing", "SWING", K_INT, 50, 75, 50, 0, U_PCT, PIC_SPEED, 0, 0 };
    par[s][n++] = (fd_param){ CRB + 8 * s + 2, "Pattern", "PATTERN", K_INT, 1, 12, 1, 0, 0, PIC_DIR, 0, 0 };
    par[s][n++] = (fd_param){ CRB + 8 * s + 3, "Rotate", "ROTATE", K_INT, -5, 6, 0, 0, 0, PIC_DIR, 0, 0 };
    par[s][n++] = (fd_param){ CRB + 8 * s + 4, "Hold", "HOLD", K_TOGGLE, 0, 1, 0, 0, 0, PIC_MODE, 0, OFFON };
    par[s][n++] = (fd_param){ CRB + 8 * s + 5, "Retrigger", "RETRIG", K_TOGGLE, 0, 1, 1, 0, 0, PIC_MODE, 0, OFFON };
    memcpy(page[s], src->page, sizeof(fd_page) * (size_t)src->npage);
    page[s][src->npage] = (fd_page){ "PLAY", CRB_N, { CRB + 8 * s, CRB + 8 * s + 1, CRB + 8 * s + 2, CRB + 8 * s + 3, CRB + 8 * s + 4, CRB + 8 * s + 5 } };
    dev[s] = *src;
    dev[s].par = par[s], dev[s].npar = n, dev[s].page = page[s], dev[s].npage = src->npage + 1;
    return &dev[s];
}
int crp_slot(int id) { return (id - CRB) / 8; }
int crp_get(int t, int id)                       /* the number as its knob holds it */
{
    const int s = crp_slot(id), i = (id - CRB) % 8;
    const int16_t v = s >= 0 && s < FD_NMFX ? P.t[t].mblob[s][2 + i] : 0;
    return i >= 4 ? v & 1 : v;
}
int shape_chord(int t)                           /* the chord the strings follow now */
{
    float v[ST_VIEW];
    st_view(t, v);
    return (int)v[0] < 0 ? 0 : (int)v[0] % ST_NCHORD;
}
float shape_get(int t, int id)
{
    const fd_track *k = &P.t[t];
    const int chord = shape_chord(t);
    int8_t f[ST_NS];
    if (id == SHP_KEEP)
        return st_edited(k->sblob, k->synth, chord) >= 0 ? 1.0f : 0.0f;
    st_shape(k->sblob, k->synth, chord, f);
    return (float)(f[(id - SHP) % ST_NS] + 1);
}
/* a zone's sound by name: its file's, without the folders or the ending */
const char *c_zone_name(int t, int z, char *out, int cap)
{
    const char *p = P.t[t].slot[z & (FD_NSLOT - 1)].path, *b = strrchr(p, '/'), *dot;
    int n;
    b = b ? b + 1 : p;
    if (!strncmp(b, "page:", 5))
        b += 5;
    dot = strrchr(b, '.');
    n = (int)(dot && dot > b ? dot - b : (long)strlen(b));
    snprintf(out, (size_t)cap, "%.*s", n, b);
    if (!out[0])
        snprintf(out, (size_t)cap, "NO SOUND");
    return out;
}
/* a sound's name that ends in a note's name (C3, F#2, Bb1) or a key's number: that key, as the page reads it; else -1 */
int zone_key_of_name(const char *path)
{
    const char *base = strrchr(path, '/'), *dot;
    char b[200];
    int n, k, oct, neg;
    base = base ? base + 1 : path;
    dot = strrchr(base, '.');
    n = (int)(dot ? dot - base : (long)strlen(base));
    if (n <= 0 || n >= (int)sizeof b)
        return -1;
    memcpy(b, base, (size_t)n), b[n] = 0;
    if (isdigit((unsigned char)b[n - 1])) {
        int i0 = n - 1, i, sharp, pass;
        oct = b[i0] - '0';
        neg = i0 > 0 && b[i0 - 1] == '-';
        i0 -= neg ? 2 : 1;
        for (pass = 0; pass < 2; pass++) {              /* with a sharp or flat before the octave, then without: "hat_b3" is B3 (as the page's pattern finds it) */
            i = i0, sharp = 0;
            if (pass == 0 && i >= 0 && (b[i] == '#' || b[i] == 's' || b[i] == 'b'))
                sharp = b[i] == 'b' ? -1 : 1, i--;
            else if (pass == 0)
                continue;
            if (i >= 0 && strchr("ABCDEFGabcdefg", b[i]) && (i == 0 || !isalpha((unsigned char)b[i - 1]))) {
                static const int SEMI[7] = { 9, 11, 0, 2, 4, 5, 7 };
                k = SEMI[toupper((unsigned char)b[i]) - 'A'] + sharp + 12 * ((neg ? -oct : oct) + 1);
                if (k >= 0 && k < 128)
                    return k;
            }
        }
        for (i = n - 1; i >= 0 && isdigit((unsigned char)b[i]); i--)
            ;
        k = atoi(b + i + 1);
        if (n - 1 - i >= 2 && n - 1 - i <= 3 && k < 128)
            return k;
    }
    return -1;
}
static const fd_dev *sound_dev(int t) { return P.t[t].type == TY_KIT ? kit_dev(t) : P.t[t].type == TY_AUDIO ? loop_dev(t) : P.t[t].type == TY_SAMPLER ? smp_dev(t) : is_zones(t) ? zones_dev(t) : is_strum(t) ? strum_dev(t) : dev_of(t, DV_SOUND); }

/* MIX as the wheel finds it: the strip's own page, and one more, ROUTES (docs/DESIGN.md 6 puts the track's output and
 * input on MIX; docs/M0-AUDIT.md 47). Where the track's sound goes, which other track its notes also play, the MIDI
 * channel its notes go out on, which notes from outside it plays, and whether it hears the sound coming in. They are
 * no device's values: each is a route, made and taken away by ROUTE. Numbered from RT here; their knobs' target is
 * DV_ROUTE. An audio track has no notes, so its page has the two that are sound */
static const fd_dev *mix_dev(int t)
{
    static const char *const TO[FD_NT + 1] = { "MASTER", "TRACK 1", "TRACK 2", "TRACK 3", "TRACK 4", "TRACK 5", "TRACK 6", "TRACK 7", "TRACK 8" };
    static const char *const ALSO[FD_NT + 1] = { "NONE", "TRACK 1", "TRACK 2", "TRACK 3", "TRACK 4", "TRACK 5", "TRACK 6", "TRACK 7", "TRACK 8" };
    static const char *const CH[18] = { "OFF", "CH 1", "CH 2", "CH 3", "CH 4", "CH 5", "CH 6", "CH 7", "CH 8", "CH 9", "CH 10", "CH 11", "CH 12", "CH 13", "CH 14", "CH 15", "CH 16", "MPE" };
    static const char *const CHIN[17] = { "ALL", "CH 1", "CH 2", "CH 3", "CH 4", "CH 5", "CH 6", "CH 7", "CH 8", "CH 9", "CH 10", "CH 11", "CH 12", "CH 13", "CH 14", "CH 15", "CH 16" };
    static const char *const SIDE[4] = { "OFF", "BOTH", "LEFT", "RIGHT" };
    static const char *const FROM[AF_NONE + 1] = { "EXT IN", "EXT LEFT", "EXT RIGHT", "THE MIX", "TRACK 1", "TRACK 2", "TRACK 3", "TRACK 4", "TRACK 5", "TRACK 6", "TRACK 7", "TRACK 8", "NO INPUT" };
    static const char *const MON[3] = { "OFF", "IN", "AUTO" };
    static fd_param par[MX_NP + RT_N];
    static fd_page page[2][2];
    static fd_dev dev[2];
    const int audio = P.t[t].type == TY_AUDIO;
    if (!dev[audio].name) {
        const fd_dev *src = dev_of(t, DV_MIX);
        memcpy(par, src->par, sizeof(fd_param) * MX_NP);
        par[MX_NP + 0] = (fd_param){ RT_OUT, "Sound Goes To", "OUTPUT", K_CHOICE, 0, FD_NT, 0, 0, 0, PIC_RT_OUT, 0, TO };
        par[MX_NP + 1] = (fd_param){ RT_NOTES, "Notes Also Play", "NOTES TO", K_CHOICE, 0, FD_NT, 0, 0, 0, PIC_RT_NOTES, 0, ALSO };
        par[MX_NP + 2] = (fd_param){ RT_MOUT, "Notes Out As MIDI", "MIDI OUT", K_CHOICE, 0, FD_MPE, 0, 0, 0, PIC_RT_MOUT, 0, CH };
        par[MX_NP + 3] = (fd_param){ RT_MIN, "MIDI From Channel", "MIDI IN", K_CHOICE, 0, 16, 0, 0, 0, PIC_RT_MIN, 0, CHIN };
        par[MX_NP + 4] = (fd_param){ RT_IN, "Hears The Input", "INPUT", K_CHOICE, 0, 3, 0, 0, 0, PIC_RT_IN, 0, SIDE };
        par[MX_NP + 5] = (fd_param){ RT_FROM, "Audio From", "AUDIO FROM", K_CHOICE, 0, AF_NONE, 0, 0, 0, PIC_RT_IN, 0, FROM };
        par[MX_NP + 6] = (fd_param){ RT_MON, "Monitor", "MONITOR", K_CHOICE, 0, 2, 0, 0, 0, PIC_RT_IN, 0, MON };
        page[audio][0] = src->page[0];
        page[audio][1] = audio ? (fd_page){ "ROUTES", 3, { RT_OUT, RT_FROM, RT_MON } } : (fd_page){ "ROUTES", 6, { RT_OUT, RT_NOTES, RT_MOUT, RT_MIN, RT_FROM, RT_MON } };
        dev[audio] = *src;
        dev[audio].par = par, dev[audio].npar = MX_NP + RT_N, dev[audio].page = page[audio], dev[audio].npage = 2;
    }
    return &dev[audio];
}
float route_get(int t, int id)
{
    const fd_track *k = &P.t[t];
    return id == RT_OUT ? (k->nomst ? m_route_first(k->outs) : 0) : id == RT_NOTES ? m_route_first(k->evs) : id == RT_MOUT ? k->mo : id == RT_MIN ? k->mi : id == RT_FROM ? k->afrom : id == RT_MON ? k->mon : k->ain;
}
/* the ROUTE command for one of them at a value: its two ports, whether it is made, and its channel or side */
void route_ports(int t, int id, int v, int *a, int *b, int *make, float *n)
{
    const fd_track *k = &P.t[t];
    *n = 0;
    switch (id) {
    case RT_OUT: *a = 4 * t + PT_AU_OUT, *b = v ? 4 * (v - 1) + PT_AU_IN : PT_MASTER, *make = 1; break;
    case RT_NOTES: *a = 4 * t + PT_EV_OUT, *b = 4 * ((v ? v : k->evs ? m_route_first(k->evs) : 1) - 1) + PT_EV_IN, *make = v != 0; break;
    case RT_MOUT: *a = 4 * t + PT_EV_OUT, *b = PT_MIDI_OUT, *make = v != 0, *n = (float)v; break;
    case RT_MIN: *a = PT_MIDI_IN, *b = 4 * t + PT_EV_IN, *make = v != 0, *n = (float)v; break;
    default: *a = PT_AUDIO_IN, *b = 4 * t + PT_AU_IN, *make = v != 0, *n = (float)(v > 0 ? v - 1 : 0); break;
    }
}
int c_pad_page(int t) { return P.t[t].type == TY_KIT && C.dev[t] == DV_SOUND && C.indev[t] && !C.trig_view && !C.pads_view && C.page[t][DV_SOUND] == kit_dev(t)->npage - 2; }
int c_lay_page(int t) { return P.t[t].type == TY_KIT && C.dev[t] == DV_SOUND && C.indev[t] && !C.trig_view && !C.pads_view && C.page[t][DV_SOUND] >= kit_dev(t)->npage - 1; }
/* A device the project names that is not loaded here, in the place of track t's instrument (pad -1) or of a kit's
 * pad (store.c, st_missing): "NEEDS MYCELIUM (mycelium.engine v1)", or brief, for the screen's narrow places, "NEED
 * MYCELIUM". 0: none. (A project without any such device costs nothing here) */
const char *c_needs(int t, int pad, int brief)
{
    static char b[2][96];
    char *o = b[brief != 0];
    if (!P.nattic || t < 0 || t >= FD_NT || !st_missing(&P, t, pad < 0 ? "src" : "pad", pad < 0 ? 0 : pad, o, (int)sizeof b[0]))
        return 0;
    if (brief) {                                        /* "NEEDS NAME (uid vN)": the name alone */
        char *cut = strstr(o, " (");
        if (cut)
            *cut = 0;
        memmove(o + 4, o + 5, strlen(o + 5) + 1);       /* (NEEDS to NEED) */
    }
    return o;
}
/* what a place of a kit holds, by name: a pad's own place, or one of a pad's further layers */
const char *c_slot_name(int t, int slot)
{
    const fd_slot *s = &P.t[t].slot[slot & (FD_NSLOT - 1)];
    if (P.t[t].type == TY_KIT && (slot & (FD_NSLOT - 1)) < FD_NPAD && c_needs(t, slot & (FD_NSLOT - 1), 0))
        return c_needs(t, slot & (FD_NSLOT - 1), 0);    /* a device not loaded here in its place: what plays there is not what the project wants */
    if (P.t[t].type == TY_KIT && m_pad_empty(s))
        return "EMPTY";
    return s->src == SRC_DRUM ? m_drum_preset_name(!strncmp(s->path, "drum:", 5) ? atoi(s->path + 5) : 0) : s->src == SRC_EXT ? dev_engine(s->eng)->name : d_sample_name(t, slot & (FD_NSLOT - 1));
}
const char *c_pad_name(int t, int pad)
{
    const fd_slot *s = &P.t[t].slot[pad & (FD_NPAD - 1)];
    if (P.t[t].type == TY_KIT && c_needs(t, pad & (FD_NPAD - 1), 0))      /* a device not loaded here in its place (c_needs) */
        return c_needs(t, pad & (FD_NPAD - 1), 0);
    if (P.t[t].type == TY_KIT && m_pad_empty(s))        /* a pad that holds nothing (docs/M0-AUDIT.md 50) */
        return "EMPTY";
    return s->src == SRC_DRUM ? m_drum_preset_name(!strncmp(s->path, "drum:", 5) ? atoi(s->path + 5) : 0) : s->src == SRC_EXT ? dev_engine(s->eng)->name : d_sample_name(t, pad & (FD_NPAD - 1));
}
/* what the device in front is called aloud: a modulator by its kind and its slot, "LFO 2", so two of a kind are told
 * apart (review B5); any other by its own word */
static const fd_dev MAC_DEV;
const char *dev_say_at(int t, int dv)
{
    static char b[24];
    const int s = DV_MOD_SLOT(dv);
    if (s < 0 || P.t[t].mod[s] == MO_NONE)
        return c_dev_at(t, dv)->say;
    snprintf(b, sizeof b, "%s %d", FD_MOD_NAME[P.t[t].mod[s] % MO_N], s + 1);
    return b;
}
const char *c_dev_say(int t) { return dev_say_at(t, C.dev[t]); }
const fd_dev *c_dev_at(int t, int dv) { return dv == DV_MACS ? &MAC_DEV : dv == DV_MODADD ? &MODADD_DEV : dv == DV_MADD ? &MADD_DEV : dv == DV_ADD ? &ADD_DEV : dv == DV_SEQ ? seq_dev(t) : dv == DV_SOUND ? sound_dev(t) : dv == DV_MIX ? mix_dev(t) : mfx_dev(t, dv); }
const fd_dev *c_dev(int t) { return c_dev_at(t, C.dev[t]); }
/* a step with no job: dark, and dead to a press (R3) */
int c_step_dead(int t, const fd_clip *c, int s)
{
    if (t >= FD_NT)                                     /* a strip's: only what is past the clip (255) */
        return m_dead(c, s);
    const int own = laning(t) ? c->lane[P.t[t].pad_sel & (FD_NLANE - 1)].len : 0;
    if (P.t[t].type == TY_AUDIO)                        /* an audio track's clips are sound: it has no steps */
        return 1;
    return c_tumbling(t) || m_dead(c, s) || (own && s >= own);
}
int c_dev_off(int t, int dv)
{
    const int slot = DV_INS_SLOT(dv);
    if (DV_MFX_SLOT(dv) >= 0)                           /* a MIDI effect: the zone's own bits */
        return (P.t[t].moff >> DV_MFX_SLOT(dv) & 1) != 0;
    if (DV_MOD_SLOT(dv) >= 0)                           /* a modulator: the track's bits for them */
        return (P.t[t].modoff >> DV_MOD_SLOT(dv) & 1) != 0;
    return (P.t[t].off & (dv == DV_SEQ ? OFF_SEQ : dv == DV_SOUND ? OFF_SOUND : slot >= 0 ? OFF_INS << slot : 0)) != 0;
}
/* The device the wheel stood on has gone (a page took it out, or Undo did): the wheel stands on what is there now,
 * the box before MIX, which is the + or the last effect */
int sx_chain(int s, uint8_t *bx, int plist);
void chain_fix(void)
{
    int t;
    for (t = 0; t < FD_NT; t++) {
        int ch[NCHAIN], n = c_chain(t, ch), i, found = 0;
        for (i = 0; i < n; i++)
            found |= ch[i] == C.dev[t];
        if (!found) {                                   /* a modulator gone: the last box of all (theirs, past MIX); else the box before MIX */
            int im = n - 1;
            while (im > 0 && ch[im] != DV_MIX)
                im--;
            C.dev[t] = DV_MOD_SLOT(C.dev[t]) >= 0 || C.dev[t] == DV_MODADD ? ch[n - 1] : ch[im > 0 ? im - 1 : 0];
            C.indev[t] = 0, C.page[t][C.dev[t]] = 0;
        }
        if (C.dev[t] != DV_MACS && (n = c_dev_at(t, C.dev[t])->npage) > 0 && C.page[t][C.dev[t]] >= n)     /* another device in the box, put there by a page: the page shown is one it
                                                           has, the last, where its knobs are already (c_page). MACROS sees to its own (c_mac_page) */
            C.page[t][C.dev[t]] = n - 1;
        if (C.page[t][DV_SOUND] < 0 && !sound_dev(t)->front)    /* the pad chosen now holds a drum synth: it has no sample to stand on */
            C.page[t][DV_SOUND] = 0;
    }
    for (t = 0; t < 3; t++) {                           /* a return's or the master's box gone (an undo took its modulator or effect away): as a track's, the
                                                           last box of all for a modulator, else the box before MIX, out of its pages (BETA-18-REVIEW C5, 303) */
        uint8_t bx[24];
        const int n = sx_chain(t, bx, 0);
        int i, found = 0, im;
        for (i = 0; i < n; i++)
            found |= bx[i] == C.sxsel[t];
        if (found || n < 1)
            continue;
        for (im = n - 1; im > 0 && bx[im] != 0; im--)
            ;
        C.sxsel[t] = C.sxsel[t] >= SXB_MOD0 && C.sxsel[t] <= SXB_MODADD ? bx[n - 1] : bx[im > 0 ? im - 1 : 0];
        if (C.sxin[t] == 2)
            C.sxin[t] = 1;
    }
}

int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
void strum_say(int t);
float clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }

/* ------------------------------------------------------------------ what is chosen, in step with every client */
/* The chosen track and each track's chosen device are the project's (docs/M0-AUDIT.md 49): a page shows what the unit
 * has chosen and the unit what a page has. Whichever side moved since the two last agreed wins: the unit's own move
 * is sent as a command; another's is taken up here. The + on the belt is the unit's alone and is not sent. */
static int dev_code(int dv) { return dv == DV_SEQ ? 0 : dv == DV_SOUND ? 1 : DV_INS_SLOT(dv) >= 0 ? 2 + DV_INS_SLOT(dv) : dv == DV_MIX ? 6 : DV_MFX_SLOT(dv) >= 0 ? 7 + DV_MFX_SLOT(dv) : DV_MOD_SLOT(dv) >= 0 ? 7 + FD_NMFX + DV_MOD_SLOT(dv) : dv == DV_MACS ? FD_DEV_MACROS : -1; }
static int code_dev(int t, int code)
{
    if (code == FD_DEV_MACROS)
        return P.t[t].type != TY_EMPTY ? DV_MACS : -1;
    if (code >= 7 && code < 7 + FD_NMFX)                /* a MIDI effect, by its place */
        return code - 7 < m_mfx_n(&P.t[t]) && P.t[t].type != TY_AUDIO ? DV_MFX1 + code - 7 : -1;
    if (code >= 7 + FD_NMFX && code < 7 + FD_NMFX + FD_NMOD)    /* a modulator, by its slot */
        return code - 7 - FD_NMFX < m_mod_n(&P.t[t]) ? DV_MOD1 + code - 7 - FD_NMFX : -1;
    return code == 0 ? DV_SEQ : code == 1 ? DV_SOUND : code >= 2 && code <= 5 ? (code - 2 < m_insert_n(&P.t[t]) ? DV_OF_SLOT(code - 2) : -1) : code == 6 ? DV_MIX : -1;
}
void track_select(int t);
int cmd(int op, int t, int c, int a, int b, int d, float v);
int fxopt_n(void);
int fxo_kind(void);
const char *sx_name(int s);
int tools_sound(void);
void sx_dev_copy(int s, int pl);
void sx_dev_paste(int s, int pl);
void e8sw_text(int row, char *out, int cap);
void dev_copy(int place);
void dev_paste(int place);
void br_say(void);
void sel_sync(void)
{
    int t, code;
    if (!C.syn_on) {                                    /* at the start the project's choice stands */
        C.syn_on = 1, C.syn_trk = C.trk;
        for (t = 0; t < FD_NT; t++)
            C.syn_dev[t] = dev_code(C.dev[t]);
    }
    if (C.trk != C.syn_trk) {
        cmd(FC_TRACK_CHOOSE, -1, -1, C.trk, 0, 0, 0);
        C.syn_trk = C.trk;
    } else if (P.trk != C.syn_trk && P.trk < FD_NT) {
        C.syn_trk = P.trk;
        if (!C.sampling && !C.ov)                       /* (a layer that has the surface is left where it is; it follows when it is left) */
            track_select(P.trk);
        else
            C.trk = P.trk, C.bank = C.trk / 4;
    }
    t = C.trk, code = dev_code(C.dev[t]);
    if (code >= 0 && code != C.syn_dev[t]) {
        cmd(FC_DEVICE_CHOOSE, t, -1, code, 0, 0, 0);
        C.syn_dev[t] = code;
    } else if (P.t[t].dev_sel != C.syn_dev[t]) {
        const int dv = code_dev(t, P.t[t].dev_sel);
        C.syn_dev[t] = P.t[t].dev_sel;
        if (dv >= 0 && dv != C.dev[t]) {
            C.dev[t] = dv;
            if (C.mode == MODE_NOTE && !C.indev[t] && !C.ov && !C.sampling)
                C.belt_until = C.now + 900u, C.belt_off = 0;   /* the belt comes up on the box now chosen, and it is said */
            say("%s", c_dev_say(t));
        }
    }
}

/* ------------------------------------------------------------------ what takes the screen for a second */
void toast(const char *a, const char *b)
{
    if (g_hush)
        return;
    snprintf(C.toast[0], sizeof C.toast[0], "%s", a);
    snprintf(C.toast[1], sizeof C.toast[1], "%s", b ? b : "");
    C.toast_until = C.now + (c_arr() ? 1500u : 1000u), C.toast_cut = 0;      /* (in the arranger a strip over the clips, which is smaller and in nobody's way: 802) */
}

void msg(const char *a, const char *b)            /* a message, shown and said */
{
    toast(a, b);
    say("%s %s", a, b ? b : "");
}
void lo_refuse(const char *what, const char *why)  /* a gesture with no meaning among the returns: shown and said, as a track's refusals are (260) */
{
    toast(what, c_lo_on());
    say("%s %s. %s", what, c_lo_on(), why);
}
void c_lo_refuse(const char *what, const char *why) { lo_refuse(what, why); }     /* (the FM-1's, in the Move's words: U5, 328) */

/* What a press did, on the screen as it is in the voice (docs/M0-AUDIT.md 98): a step copied, pasted or cut and a page
 * turned to were only said. The same two lines every other result has; the voice keeps its own sentence */
void shown(const char *what, int n, const char *did)
{
    if (g_hush)
        return;
    char a[20];
    snprintf(a, sizeof a, "%s %d", what, n);
    toast(a, did);
}

void pop_text(const char *label, const char *num, const char *unit, float v)
{
    if (g_hush)
        return;
    C.pop = POP_TEXT;
    snprintf(C.pop_label, sizeof C.pop_label, "%s", label);
    snprintf(C.pop_num, sizeof C.pop_num, "%s", num);
    snprintf(C.pop_unit, sizeof C.pop_unit, "%s", unit ? unit : "");
    C.pop_v = v;
    C.pop_until = C.now + 1000u;
}

/* ------------------------------------------------------------------ every change is a command (docs/M0-AUDIT.md 33)
 * Nothing below writes the project or the sequencer: it reads them, and sends the record a page sends for the same
 * change (cmd.def). So a page beside the Move is told of each change by itself, a change can be refused in words, and
 * there is one journal for undo.
 *
 * A step for undo: the first command of a gesture that changes a clip keeps the clip as it was (it goes without
 * FD_CF_CONT), under the name the screen gives an undo; the gesture's other commands go on from it. keep() says the
 * next change begins a step; keep_once() says so only if the gesture in hand (a held step, a touched knob) has not
 * begun one yet. A change that follows neither is not a step by itself, as it never was here. */
int fd_ctl_cmd(const fd_cmd *k, const void *blob, int nblob, fd_reply *r);      /* app.c: done at once, under the lock this runs under */

fd_reply R;                                      /* the last command's answer */
const char *g_keep;                              /* the name of the step the next clip change begins; 0: it goes on */
int g_keep_once;

/* a new copy of any kind replaces "Copy let go: the next step pastes once" waiting (273; the design session's answer, 275) */
void cb_unarm(void) { C.cb_armed = 0, C.cb_hold = 0; }
void keep(const char *what) { g_keep = what, g_keep_once = 0; }
void keep_once(const char *what)
{
    if (!C.edit_open)
        g_keep = what, g_keep_once = 1;
}

int cmdq(int op, int t, int c, int dv, int a, int b, int d, float v, const void *blob, int nblob)
{
    fd_cmd k;
    memset(&k, 0, sizeof k);
    k.op = (uint16_t)op, k.flags = (uint16_t)(g_keep ? 0 : FD_CF_CONT);
    k.t = (int16_t)t, k.c = (int16_t)c, k.dv = (int16_t)dv, k.pad = -1, k.a = a, k.b = b, k.d = d, k.v = v;
    if (g_keep)
        fd_cmd_undo_name(g_keep);
    if (!fd_ctl_cmd(&k, blob, nblob, &R)) {
        fd_cmd_undo_name(0);
        return 0;
    }
    return 1;
}
/* a change to a clip: the one that begins a step for undo uses the step up */
/* a change that was refused: shown for a second and said whole. The budget's refusal has words of its own for the
 * screen (docs/M6-PLAN.md) */
int g_heldby = -1, g_heldby_t;                   /* while a knob is turned: the macro that holds its value, else -1 (enc_turn); whose macro it is (295) */
const char *c_mac_said(int t, int m, char *out, int cap)       /* a macro's name aloud: "the macro Tone Sweep"; one with no name, "macro 1". t a track, or FD_NT + s a return's or the master's (295) */
{
    const fd_mm *k = m_mm(&P, t);
    char mb[12];
    int i, n;
    if (!k->macname[m][0]) {
        snprintf(out, (size_t)cap, "macro %d", m + 1);
        return out;
    }
    n = snprintf(out, (size_t)cap, "the macro %s", mm_mac_name(k, m, mb));
    for (i = 11; i < n && i < cap - 1; i++)             /* (kept in capitals, which a voice may spell) */
        if (out[i - 1] != ' ')
            out[i] = (char)tolower((unsigned char)out[i]);
    return out;
}
static void refused_say(void);
void refused(void)
{
    if (g_hush)                                         /* (a REC_BUSY refusal said already in this event: 465) */
        return;
    if (R.code != FD_E_REC_BUSY) {                      /* any other refusal: as it was (470); told by its code, not its words (488) */
        refused_say();
        return;
    }
    if (g_enc_now >= 0 && g_enc_now < 32) {             /* a knob: at most once a second (470; the FM-1's at 16 and up, 477) */
        if ((g_enc_busy_had >> g_enc_now & 1) && C.now - g_enc_busy_at[g_enc_now] < 1000u) {
            if (g_ev)
                g_hush = 1;
            return;
        }
        g_enc_busy_had |= 1u << g_enc_now, g_enc_busy_at[g_enc_now] = C.now;
    }
    refused_say();
    if (g_ev)
        g_hush = 1;
}
static void refused_say(void)
{
    if (g_heldby >= 0 && R.code == FD_E_HELD_BY_MACRO) {      /* (named: docs/mockups/move-screen 14) */
        char mb[12], w[32];
        toast("HELD BY", mm_mac_name(m_mm(&P, g_heldby_t), g_heldby, mb));     /* (a return's macro by its own name, never the hidden track's: BETA-18-REVIEW B8, 295) */
        c_mac_said(g_heldby_t, g_heldby, w, sizeof w);
        w[0] = (char)toupper((unsigned char)w[0]);
        say("%s holds that value: turn the macro", w);
        return;
    }
    if (R.code == FD_E_NO_ROOM) toast("TOO MUCH", "TAKE ONE OUT");     /* (by its code, not its words: 496) */
    else if (R.code == FD_E_HELD_BY_MACRO) toast("HELD BY", "A MACRO");     /* one of the kit's macros holds the value (docs/M0-AUDIT.md 80) */
    else toast("NOT DONE", "");
    say("%s", R.err);
}
int clipx(int op, int t, int c, int a, int b, int d, float v)
{
    if (!cmdq(op, t, c, -1, a, b, d, v, 0, 0)) {
        refused();
        return 0;
    }
    if (g_keep && g_keep_once)
        C.edit_open = 1;
    g_keep = 0;
    return 1;
}
int clip(int op, int a, int b, int d, float v) { return clipx(op, c_lo(), c_lo_sel(c_lo()), a, b, d, v); }     /* (the lane owner's: a strip's too, 255) */
/* STRUM's shape (review E8): a string's fret set (v 0 X, 1 OPEN, 2.. fret 1..), or SHAPE turned to FOUND (forget the
 * one kept) or YOURS (keep the one found). Written into the track's data as the page writes it: the chord, tuning * 16
 * + capo, six frets; forgetting moves the last kept one into its place. One step of undo for the turn */
int shape_set(int t, int id, int v)
{
    const fd_track *k = &P.t[t];
    const int chord = shape_chord(t), key = (int)lroundf(k->synth[ST_TUNING]) * 16 + (int)lroundf(k->synth[ST_CAPO]), n = k->sblob[0] < 0 ? 0 : k->sblob[0] > ST_NEDIT ? ST_NEDIT : k->sblob[0];
    const int ed = st_edited(k->sblob, k->synth, chord), at = ed < 0 ? n : (ed - 1) / ST_EDITN;
    int8_t f[ST_NS];
    int w[2 + 2 * ST_EDITN], nw = 0, i, s;          /* (index, value) pairs */
    if (!chord) {
        toast("NO CHORD", "");
        say("The strings are open: choose a chord first");
        return 0;
    }
    if (id == SHP_KEEP) {
        if (v >= 1 && ed < 0) {                         /* YOURS: the shape found, kept as it is */
            if (n >= ST_NEDIT) {
                toast("31 SHAPES", "KEPT");
                say("Thirty-one shapes are kept already. Forget one first");
                return 0;
            }
            st_find(k->synth, chord, f);
            w[nw++] = 1 + at * ST_EDITN, w[nw++] = chord, w[nw++] = 2 + at * ST_EDITN, w[nw++] = key;
            for (s = 0; s < ST_NS; s++)
                w[nw++] = 3 + at * ST_EDITN + s, w[nw++] = f[s];
            w[nw++] = 0, w[nw++] = n + 1;
        } else if (v < 1 && ed >= 0) {                  /* FOUND: the kept one forgotten, the last moved into its place */
            for (i = 0; i < ST_EDITN; i++)
                w[nw++] = 1 + at * ST_EDITN + i, w[nw++] = k->sblob[1 + (n - 1) * ST_EDITN + i];
            w[nw++] = 0, w[nw++] = n - 1;
        } else
            return 1;
    } else {
        s = (id - SHP) % ST_NS;
        if (s >= st_strings((int)lroundf(k->synth[ST_TUNING])))
            return 0;
        if (ed < 0 && n >= ST_NEDIT) {
            toast("31 SHAPES", "KEPT");
            say("Thirty-one shapes are kept already. Forget one first");
            return 0;
        }
        st_shape(k->sblob, k->synth, chord, f);
        f[s] = (int8_t)(v < 0 ? -1 : v > ST_FRETS + 1 ? ST_FRETS : v - 1);
        if (ed < 0)
            w[nw++] = 1 + at * ST_EDITN, w[nw++] = chord, w[nw++] = 2 + at * ST_EDITN, w[nw++] = key;
        for (i = 0; i < ST_NS; i++)
            w[nw++] = 3 + at * ST_EDITN + i, w[nw++] = f[i];
        if (ed < 0)
            w[nw++] = 0, w[nw++] = n + 1;
    }
    keep_once("SHAPE");
    for (i = 0; i < nw; i += 2) {
        if (!cmdq(FC_DEV_BLOB, t, -1, DV_SOUND, w[i], w[i + 1], 0, 0, 0, 0)) {
            refused();
            g_keep = 0;
            return 0;
        }
        if (!i && g_keep && g_keep_once)
            C.edit_open = 1;
        g_keep = 0;
    }
    return 1;
}
/* any other change: it is no step for undo, and leaves one that is waiting to begin as it is */
int cmd(int op, int t, int c, int a, int b, int d, float v)
{
    const char *const was = g_keep;
    int ok;
    g_keep = 0;
    if (op == FC_LAUNCH && c >= 0 && c_oclip(t) >= 0)     /* a clip of the session chosen or launched on its track: the own clip open is let go, the same slot chosen again too (651) */
        oc_none();
    ok = cmdq(op, t, c, -1, a, b, d, v, 0, 0);
    g_keep = was;
    if (!ok)
        refused();
    return ok;
}
/* a return's or the master's effect put in, replaced, moved, switched or taken out: one step of undo, as a track's effect is
 * (FC_STRIP_FX keeps one only when it is not sent continuing, and cmd() sends everything continuing: E1, docs/M0-AUDIT.md 301) */
int sx_fx(int s, int op, int pl, float v)
{
    const char *const was = g_keep;
    int ok;
    g_keep = op == 2 ? "EFFECT ORDER" : "EFFECT";
    ok = cmdq(FC_STRIP_FX, -1, -1, -1, s, op, pl, v, 0, 0);
    g_keep = was;
    if (!ok)
        refused();
    return ok;
}
/* a device's value. step < 0: the value itself; else its lock on that step of the chosen clip. Quiet: the caller says
 * what a refusal means */
int param(int t, int dv, int id, float v, int step)
{
    const int clipval = (dv == DV_SEQ && id >= CL_SPEED) || (dv == DV_SOUND && P.t[t & (FD_NT - 1)].type == TY_AUDIO), ok = cmdq(FC_PARAM_SET, t, step >= 0 || (clipval && t < FD_NT && c_oclip(t) >= 0) ? c_lo_sel(t) : -1, dv, id, step, 0, v, 0, 0);
    if (ok && g_keep && (step >= 0 || clipval)) {
        if (g_keep_once)
            C.edit_open = 1;
        g_keep = 0;
    }
    return ok;
}

int dbl(int *last, uint32_t *t, int i)           /* the second press of a double click on i */
{
    if (*last == i && C.now - *t < FD_DOUBLE_MS) {
        *last = -1;
        return 1;
    }
    *last = i, *t = C.now;
    return 0;
}

/* ------------------------------------------------------------------ the focus */
/* The device the encoders and the pictograms belong to: the one under the wheel, at the chain as inside it. What the
 * belt shows chosen is what the knobs turn. */
static int cur_dv(void) { return C.tset ? DV_MIX : C.trig_view ? DV_SEQ : C.pads_view ? DV_PADS : C.dev[C.trk]; }

const fd_page *c_page(int *count)
{
    const int t = C.trk, dv = cur_dv();
    const fd_dev *d = dv == DV_ADD || dv == DV_MADD || dv == DV_MACS ? c_dev(t) : dv == DV_SEQ && !C.trig_view ? seq_dev(t) : dv == DV_SOUND ? sound_dev(t) : dv == DV_MIX ? mix_dev(t) : mfx_dev(t, dv);
    int pg;
    if (C.tset) {                                       /* the track's settings (Shift + Step 3): its routes, then its level and its pan, on one page */
        static const fd_page TS = { "TRACK", 8, { RT_OUT, RT_FROM, RT_MOUT, RT_MIN, RT_NOTES, MX_LEVEL, MX_PAN, RT_MON } }, TSA = { "TRACK", 5, { RT_OUT, RT_FROM, MX_LEVEL, MX_PAN, RT_MON } };
        if (count)
            *count = 1;
        return P.t[t].type == TY_AUDIO ? &TSA : &TS;
    }
    if (count)
        *count = d->npage;
    if (!d->npage)
        return 0;                                       /* the +: it has no values, and the eight knobs are dark and dead */
    if (C.trig_view == 2 && c_nb())                     /* BEND: no values of a device's (809) */
        return &shape_dev()->page[1];
    if (C.trig_view || C.pads_view || !C.indev[t])     /* at the chain: the chosen device's first page, its main one */
        return &d->page[0];
    pg = C.page[t][dv];
    if (pg < 0 && DV_MFX_SLOT(dv) >= 0 && P.t[t].mfx[DV_MFX_SLOT(dv)] == MZ_HSCOPE)
        return &d->page[0];                             /* HARMONOSCOPE's front is where its knobs are: FORMAT, HOLD, HISTORY, DO (docs/HARMONOSCOPE.md) */
    return pg < 0 ? 0 : &d->page[pg >= d->npage ? d->npage - 1 : pg];
}

int c_held_steps(int out[16])
{
    int i, n = 0;
    const int lo = c_lo();
    if ((C.mode != MODE_NOTE && lo < FD_NT) || c_loop_mode() || own_steps(C.trk))      /* (an ARP's front, CHORALROOT's, GRIII's: their steps are their own, not the clip's) */
        return 0;
    for (i = 0; i < 16; i++)
        if (C.step[i].down) {
            if (out)
                out[n] = C.spage[lo] * 16 + i;          /* (the lane owner's page: a strip's held steps are its clip's, 256) */
            n++;
        }
    return n;
}

int held_page(void)                              /* Loop Mode: the page held, or -1 */
{
    int i;
    if (!c_loop_mode())
        return -1;
    for (i = 0; i < 16; i++)
        if (C.step[i].down && C.step[i].held)
            return i;
    return -1;
}

void use_held(void)
{
    int i;
    for (i = 0; i < 16; i++)
        if (C.step[i].down)
            C.step[i].held = C.step[i].used = 1;
}

/* A kit's macros as the eight knobs' values (docs/M0-AUDIT.md 99): each a value of its own kind, named as the kit names it */
static fd_param g_macpar[FD_NMAC];
static char g_macname[FD_NMAC][13], g_macsay[FD_NMAC][20];
static const fd_dev MAC_DEV = { "MACROS", "Macros", g_macpar, FD_NMAC, 0, 0, 0 };
static const fd_param *mac_param(int t, int i)        /* t: a track, or FD_NT + s a strip (248) */
{
    const fd_mm *k = m_mm(&P, t);
    i &= FD_NMAC - 1;
    if (k->macname[i][0]) snprintf(g_macname[i], sizeof g_macname[i], "%.12s", k->macname[i]), snprintf(g_macsay[i], sizeof g_macsay[i], "%.12s", k->macname[i]);
    else snprintf(g_macname[i], sizeof g_macname[i], "MACRO %d", i + 1), snprintf(g_macsay[i], sizeof g_macsay[i], "Macro %d", i + 1);
    g_macpar[i] = (fd_param){ (uint8_t)i, g_macsay[i], g_macname[i], K_CONT, 0, 100, 0, CV_LIN, U_PCT, PIC_AMOUNT, 0, 0 };
    return &g_macpar[i];
}

const fd_dev *sx_mac_dev(int s)                 /* a strip's MACROS as a device of pages, eight macros a page (248) */
{
    static const fd_page PG[2] = { { "1 TO 8", 8, { 0, 1, 2, 3, 4, 5, 6, 7 } }, { "9 TO 16", 8, { 8, 9, 10, 11, 12, 13, 14, 15 } } };
    static fd_dev d;
    int i;
    for (i = 0; i < FD_NMAC; i++)
        mac_param(FD_NT + s, i);
    d = (fd_dev){ "MACROS", "Macros", g_macpar, FD_NMAC, PG, (P.sxm[s % 3].nmac + 7) / 8, 0 };
    return &d;
}
int c_macs(void) { return C.mode == MODE_NOTE && !C.mixer && !C.tset && !C.trig_view && !C.pads_view && C.dev[C.trk] == DV_MACS && c_lo() < FD_NT; }     /* (the chosen track's MACROS in front: never while a return's steps are shown, BETA-18-REVIEW B6, 295) */
int c_mac_page(int t, int *n)
{
    const int np = (P.t[t].nmac + 7) / 8;
    if (n)
        *n = np;
    return C.page[t][DV_MACS] < np ? C.page[t][DV_MACS] : np - 1;
}
int c_mac_holds(int t, int m)                          /* t: a track, or FD_NT + s a strip (248) */
{
    const fd_mm *k = m_mm(&P, t);
    int i;
    for (i = 0; i < k->nmap; i++)
        if (k->map[i].layer == ML_MAC && (m < 0 || k->map[i].src == m))
            return 1;
    return 0;
}
/* the page of its values a return's effect shows: C.rpg, kept inside the pages the effect it holds now has */
int c_ret_page(int bus)
{
    const fd_dev *d = m_return_dev(&P, bus & 1);
    return P.ret_ins[bus & 1] && d->npage > 0 && C.rpg[bus & 1] < d->npage ? C.rpg[bus & 1] : 0;
}
int c_sx_e8(void)                                       /* a strip's EQ 8 with its first page in front: strip * 16 + place, else -1 (232) */
{
    const int s = c_sview() ? C.strk : c_sx_strip();
    int pl;
    if (s < 0 || (C.ov && !c_pl_pinned()) || C.sxin[s] != 2)
        return -1;
    pl = C.sxsel[s] - 1;
    if (pl < 0 || pl >= m_sx_n(&P, s) || m_sx_kind(&P, s, pl) != IN_EQ8 || C.sxpg[s][pl] != 0)
        return -1;
    return s * 16 + pl;
}
static int c_e8_held(int i, fd_target *o)               /* knob i of EQ 8's first page is a FREQ or a GAIN that a macro holds: o is that value (docs/mockups/move-screen 14) */
{
    const int t = C.trk, sl = c_e8(t), dv = DV_OF_SLOT(sl);
    const int16_t *B = P.t[t].iblob[sl];
    if ((i != 3 && i != 4) || (B[E8_MODE] && B[E8_EDIT]))     /* (the second set's are numbers of its block, which nothing holds) */
        return 0;
    o->track = t, o->dv = dv, o->d = dev_of(t, dv), o->p = dev_param(o->d, (B[E8_BAND] & 7) + (i == 4 ? 8 : 0)), o->trig = 0;
    return o->p && c_mac_held(o) >= 0;
}
/* knob i on a strip's MACROS page (a macro, the strip's own: FC_MACRO on FD_NT + s) or a modulator's (its values, DV_SMOD) (248) */
static int sx_mm_target(int s, int box, int i, fd_target *o)
{
    const fd_dev *d = sxb_dev(s, box);
    const int pg = *sxb_pg(s, box) < d->npage ? *sxb_pg(s, box) : 0;
    if (d->npage < 1 || i >= d->page[pg].n)
        return 0;
    if (box == SXB_MACS) {
        const int idx = d->page[pg].ids[i];
        if (idx >= P.sxm[s].nmac)
            return 0;
        o->track = FD_NT + s, o->dv = DV_MACRO, o->d = d, o->trig = 0, o->p = mac_param(FD_NT + s, idx);
        return 1;
    }
    o->track = C.trk, o->dv = sxb_dv(s, box), o->d = d, o->trig = 0, o->p = dev_param(d, d->page[pg].ids[i]);
    return o->p != 0;
}
/* a strip's knob with a step of its clip held, by the track's rule (257): its SEQ's step values are the step's trig values;
 * an effect's value is locked where the track's insert's would be (PF_LOCK); its MIX is locked too (part 34 E: a track's
 * MIX is not, from a held step); a macro or a modulator takes no lock, and its knob is dead, as a track's */
static int sx_held_ok(fd_target *o)
{
    if (!o->p)
        return 0;
    if (c_lo() < FD_NT || !c_held_steps(0))
        return 1;
    if (DV_SSEQ_S(o->dv) >= 0) {
        o->trig = o->p->id < CL_SPEED;
        return 1;
    }
    if (DV_SMIX_S(o->dv) >= 0)
        return 1;
    return (DV_SFX_S(o->dv) >= 0 || DV_RET_BUS(o->dv) >= 0) && (o->p->flags & PF_LOCK);
}
uint32_t sx_inst(int s, int dv)                  /* a strip's device, by its id: as a lock names it (257) */
{
    int i;
    if (DV_SMIX_S(dv) == s)
        return SX_MIX_INST(s);
    for (i = 0; i < m_sx_n(&P, s); i++)
        if (m_sx_dv(&P, s, i) == dv)
            return s < 2 && i == 0 ? P.id_fx[s] : P.xid[s][i];
    return 0;
}
int c_sx_trig(void) { return C.trig_view && c_lo() >= FD_NT; }     /* a strip's Trig page: its SEQ's TRIG, as a held step and a press of the wheel open a track's (256) */
int c_target(int i, fd_target *o)
{
    const int t = C.trk;
    const fd_page *pg;
    if (i == ENC_OCT) {                                 /* not a knob: the pads' octave, moved with Plus and Minus, for its card */
        o->track = t, o->dv = DV_PADS, o->d = dev_of(t, DV_PADS), o->trig = 0, o->p = dev_param(o->d, PD_OCT);
        return o->p != 0;
    }
    if (C.ov == OV_LAYOUT)                              /* the pad layouts: PAD BEND and BEND RANGE (793) */
        return c_bend_target(i, o);
    if (c_sview() && i >= 0 && i < 8 && (!C.ov || c_pl_pinned())) {     /* the returns and the master as a track (34 D): the marked box's values, MIX or an effect's page */
        const int s = C.strk, b = C.sxsel[s];
        if (C.sxin[s] == 2 && (b == SXB_MACS || sxb_mod(s, b) >= 0))     /* its MACROS' or a modulator's page (248) */
            return sx_mm_target(s, b, i, o);
        if ((b == SXB_SEQ && C.sxin[s] == 2) || c_sx_trig()) {    /* its SEQ's page (243): the held step's values, its clip's; the Trig page its TRIG (256) */
            const fd_dev *d2 = sxb_dev(s, SXB_SEQ);
            const int pg2 = c_sx_trig() ? 0 : C.sxqpg[s] < d2->npage ? C.sxqpg[s] : 0;
            if (i >= d2->page[pg2].n)
                return 0;
            o->track = C.trk, o->dv = DV_SSEQ0 + s, o->d = d2, o->trig = 0, o->p = dev_param(d2, d2->page[pg2].ids[i]);
            return sx_held_ok(o);
        }
        if (b >= 1 && b <= m_sx_n(&P, s)) {
            const int dv2 = m_sx_dv(&P, s, b - 1);
            if (c_sx_e8() >= 0)                         /* EQ 8's first page: the chosen band's knobs are its own (e8_knob, 232) */
                return 0;
            const fd_dev *d2 = dev_of(C.trk, dv2);
            const int pg2 = C.sxpg[s][b - 1] < d2->npage ? C.sxpg[s][b - 1] : 0;
            if (!d2->npage || i >= d2->page[pg2].n)
                return 0;
            o->track = C.trk, o->dv = dv2, o->d = d2, o->trig = 0, o->p = dev_param(d2, d2->page[pg2].ids[i]);
            return sx_held_ok(o);
        }
        if (b == 0) {
            const fd_dev *d2 = dev_of(C.trk, DV_SMIX0 + s);
            if (i >= d2->npar)
                return 0;
            o->track = C.trk, o->dv = DV_SMIX0 + s, o->d = d2, o->trig = 0, o->p = &d2->par[i];
            return 1;
        }
        return 0;
    }
    if (i < 0 || i > 7 || (C.ov && !c_pl_pinned()) || C.sampling || C.grab)           /* (the pinned page list: the knobs are the page's, docs/mockups/move-screen 23. Sampling Mode takes the eight knobs and has no job for them: R3) */
        return 0;
    if (c_e8(t) >= 0)                                   /* EQ 8's first page: the chosen band's knobs are its own (e8_knob); but a FREQ or a GAIN a macro holds is a value as any other (c_e8_held) */
        return c_e8_held(i, o);
    if (!C.tset && (C.mode == MODE_SESSION || C.mixer)) {
        if (C.spg == SP_CLIP)                           /* the clips: the knobs have no job */
            return 0;
        if (c_mixbank()) {                              /* the second bank (34 C): TRACK the chosen strip's level and a return's pan; else a column's own */
            int dv, id;
            if (C.spg == SP_TRACK) {
                if (i > (C.strk < 2 ? 1 : 0))
                    return 0;
                dv = DV_SMIX0 + C.strk, id = i;
            } else if (!c_mcol(i, C.spg, &dv, &id))
                return 0;
            o->track = C.trk, o->dv = dv, o->d = dev_of(C.trk, dv), o->trig = 0, o->p = dev_param(o->d, id);
            return o->p != 0;
        }
        if (C.spg == SP_TRACK) {                        /* the selected track's strip: its MIX page */
            if (i >= MX_NP)
                return 0;
            o->track = C.trk, o->dv = DV_MIX, o->d = dev_of(C.trk, DV_MIX), o->trig = 0, o->p = &o->d->par[i];
            return 1;
        }
        if (C.spg >= SP_RA) {                           /* a strip: its MIX, or the marked effect's page while in its pages (227) */
            const int s = C.spg - SP_RA, pl = C.sxsel[s] - 1;
            if (C.sxin[s] == 2 && (C.sxsel[s] == SXB_MACS || sxb_mod(s, C.sxsel[s]) >= 0))     /* its MACROS' or a modulator's page (248) */
                return sx_mm_target(s, C.sxsel[s], i, o);
            if ((C.sxin[s] == 2 && C.sxsel[s] == SXB_SEQ) || c_sx_trig()) {     /* its SEQ's page (243); the Trig page its TRIG (256) */
                const fd_dev *d2 = sxb_dev(s, SXB_SEQ);
                const int pg2 = c_sx_trig() ? 0 : C.sxqpg[s] < d2->npage ? C.sxqpg[s] : 0;
                if (i >= d2->page[pg2].n)
                    return 0;
                o->track = C.trk, o->dv = DV_SSEQ0 + s, o->d = d2, o->trig = 0, o->p = dev_param(d2, d2->page[pg2].ids[i]);
                return sx_held_ok(o);
            }
            if (C.sxin[s] == 2 && pl >= 0 && pl < m_sx_n(&P, s)) {
                const int dv2 = m_sx_dv(&P, s, pl);
                if (c_sx_e8() >= 0)                     /* (EQ 8's first page: its band's knobs, 232) */
                    return 0;
                const fd_dev *d2 = dev_of(C.trk, dv2);
                const int pg2 = C.sxpg[s][pl] < d2->npage ? C.sxpg[s][pl] : 0;
                if (!d2->npage || i >= d2->page[pg2].n)
                    return 0;
                o->track = C.trk, o->dv = dv2, o->d = d2, o->trig = 0, o->p = dev_param(d2, d2->page[pg2].ids[i]);
                return sx_held_ok(o);
            }
            {
                const fd_dev *d2 = dev_of(C.trk, DV_SMIX0 + s);
                if (i >= d2->npar)
                    return 0;
                o->track = C.trk, o->dv = DV_SMIX0 + s, o->d = d2, o->trig = 0, o->p = &d2->par[i];
                return 1;
            }
        }
        if (0) {
            const int dv = C.spg == SP_MASTER ? DV_MASTER : m_return_dv(&P, C.spg - SP_RA);
            const fd_dev *d = dev_of(C.trk, dv);
            if (DV_RET_BUS(dv) >= 0) {                  /* a chain's kind of effect on the return: its main page, as it has in a chain */
                const int pg2 = c_ret_page(DV_RET_BUS(dv));
                if (!d->npage || i >= d->page[pg2].n)
                    return 0;
                o->track = C.trk, o->dv = dv, o->d = d, o->trig = 0, o->p = dev_param(d, d->page[pg2].ids[i]);
                return o->p != 0;
            }
            if (i >= d->npar)
                return 0;
            o->track = C.trk, o->dv = dv, o->d = d, o->trig = 0, o->p = &d->par[i];
            return 1;
        }
        o->track = i, o->dv = DV_MIX, o->d = dev_of(i, DV_MIX), o->trig = 0;   /* one value, a knob a track */
        o->p = &o->d->par[MX_LEVEL + C.spg - SP_LEVEL];
        return 1;
    }
    if (c_macs()) {                                     /* the track's macros: eight of them at a time */
        const int idx = c_mac_page(t, 0) * 8 + i;
        if (P.t[t].type == TY_EMPTY || idx >= P.t[t].nmac || c_held_steps(0))
            return 0;
        o->track = t, o->dv = DV_MACRO, o->d = &MAC_DEV, o->p = mac_param(t, idx), o->trig = 0;
        return 1;
    }
    pg = c_page(0);
    if (!pg || i >= pg->n)
        return 0;
    if (i == 3 && DV_MFX_SLOT(cur_dv()) >= 0 && P.t[t].mfx[DV_MFX_SLOT(cur_dv())] == MZ_HSCOPE && lroundf(P.t[t].mfxp[DV_MFX_SLOT(cur_dv())][0]) != 4)
        return 0;                                       /* HARMONOSCOPE's DO: only while it shows SOLFEGE (docs/HARMONOSCOPE.md) */
    o->track = t, o->dv = cur_dv(), o->d = o->dv == DV_SEQ && !C.trig_view ? seq_dev(t) : o->dv == DV_SOUND ? sound_dev(t) : o->dv == DV_MIX ? mix_dev(t) : mfx_dev(t, o->dv), o->p = dev_param(o->d, pg->ids[i]), o->trig = 0;
    if (!o->p)
        return 0;
    if (o->dv == DV_MIX && o->p->id >= RT)              /* a route: no device's value, and no step can lock it */
        o->dv = DV_ROUTE;
    if (o->dv == DV_SOUND && o->p->id >= ZP && o->p->id < ZP_END && is_zones(o->track))      /* a zone's number: no device's value, and no step can lock it. (With no zones it says so: c_idle) */
        o->dv = DV_ZONE;
    if (o->dv == DV_SOUND && o->p->id >= SHP && o->p->id < SHP_END && is_strum(o->track))     /* a fret of the chord's shape: no device's value, and no step can lock it */
        o->dv = DV_SHAPE;
    if (DV_MFX_SLOT(o->dv) >= 0 && o->p->id >= CRB && P.t[o->track].mfx[DV_MFX_SLOT(o->dv)] == MZ_CROOT)   /* CHORALROOT's data: no value of its own, no lock */
        o->dv = DV_CRP;
    if (o->dv == DV_SOUND && o->p->id >= KP && P.t[o->track].type == TY_KIT)       /* the pad's routing: not the sound's, and no step can lock it. (On a kit alone: FM TONE's values go on past the thirty-second, docs/M0-AUDIT.md 102) */
        o->dv = DV_STRIP;
    if (c_held_steps(0)) {                              /* a held step: its trig values, or a lock of the sound */
        if (o->dv == DV_SEQ && o->p->id <= TG_SLIDE)
            o->trig = 1;
        else if (o->dv == DV_MIX && o->p->id < MX_NP)  /* its MIX: level, pan and the sends, locked as a return's MIX is (the owner's "Yes", 262) */
            ;
        else if (!((o->dv == DV_SOUND || DV_INS_SLOT(o->dv) >= 0 || DV_MFX_SLOT(o->dv) >= 0 || o->dv == DV_STRIP) && (o->p->flags & PF_LOCK)))      /* (of a pad's routing, how its layers share a hit: MORPH and FADE) */
            return 0;
    }
    return 1;
}
