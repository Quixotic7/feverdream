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
#include <math.h>
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "cmd.h"
#include "ctl.h"
#include "multi.h"
#include "tone.h"
#include "quartet.h"
#include "elasti.h"
#include "waves.h"
#include "strum.h"
#include "evil.h"

/* A gesture refused because its clip is being recorded into (the engine's REC_BUSY: only a page's REC_CLIP makes it) says that once and nothing of
 * success, and shows none (docs/M0-AUDIT.md 465, narrowed by 470). Within one event of c_midi (the Move's surface, and what the FM-1 forwards):
 * after `refused` has said a REC_BUSY refusal, every later word and picture of that event is held back; a knob says it at most once a second.
 * Any other refusal is said and followed as at 3d12b29 */
static int g_ev, g_hush, g_enc_now = -1;
static uint32_t g_enc_busy_at[32];                      /* when a knob last said a REC_BUSY refusal (16 and up: the FM-1's own knobs, 477) */
static uint32_t g_enc_busy_had;                         /* .. a bit a knob: it has said one */
#define say(...) (g_hush ? (void)0 : (say)(__VA_ARGS__))

fd_ctl C;

static fd_track *T(void) { return &P.t[C.trk]; }
static const fd_track *LT(void)                         /* the lane owner as a track: the chosen track, or for a strip a plain synth's (no pads, no kit: 255) */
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
static const char *c_lo_on(void) { const int lo = c_lo(); return lo >= FD_NT + 2 ? "ON THE MASTER" : "ON A RETURN"; }
int c_lo_sel(int lo) { return lo >= FD_NT ? P.ssel[(lo - FD_NT) % 3] & (FD_NC - 1) : P.t[lo].clip_sel; }
fd_clip *c_trk_clip(void) { return &T()->clip[T()->clip_sel]; }
fd_clip *c_clip(void) { const int lo = c_lo(); return lo >= FD_NT ? &P.sclip[lo - FD_NT][c_lo_sel(lo)] : c_trk_clip(); }
int c_shift(void) { return C.shift.down || C.shift_latch || C.toggle.down; }
/* Does that slot hold a clip? One with something in it: notes, locks, a polygon's notes or a sound. A slot only marked
 * as in use (it was chosen once, or emptied) is an empty slot, as the page shows it (docs/M0-AUDIT.md 49) */
int c_clip_has(int t, int c) { return P.t[t].clip[c].used && !m_clip_empty(&P.t[t].clip[c]); }
int c_loop_mode(void) { return C.mode == MODE_NOTE && (C.loop_latch || (C.loop.down && !Q.fill)); }
const char *const SP_NAME[SP_N] = { "CLIP", "TRACK", "LEVEL", "PAN", "SEND A", "SEND B", "RETURN A", "RETURN B", "MASTER" };
static const char *const RET_NAME[3] = { "DELAY", "REVERB", "CHORUS" };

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
enum { ADDI_KIT = 200, ADDI_SMP, ADDI_AUDIO };          /* in the list of what an empty track can be given, beside the synths' own numbers */
static const char *addi_name(int e) { return e == ADDI_KIT ? "KIT" : e == ADDI_SMP ? "SAMPLER" : e == ADDI_AUDIO ? "AUDIO" : dev_engine(e)->name; }
static const fd_dev ADD_DEV = { "ADD EFFECT", "Add an effect", 0, 0, 0, 0, 0 };
static const fd_dev MADD_DEV = { "ADD MIDI FX", "Add a MIDI effect", 0, 0, 0, 0, 0 };
static const fd_dev MODADD_DEV = { "ADD MOD", "Add a modulator", 0, 0, 0, 0, 0 };
/* a preset's place (as the engine counts them, core.h FD_PLACE_MFX): the device there on the chosen track */
static const fd_dev *place_dev(int place)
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
static const char *const ARP_SAY[14] = { "as played", "rest", "tie", "repeat", "low, an octave down", "high, an octave up", "power chord",
    "chord", "note 1", "note 2", "note 3", "note 4", "note 5", "note 6" };
#define LO_STRIP() (c_lo() >= FD_NT)                  /* a strip's steps are shown: no track's device front takes them (255) */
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
static int cmdq(int op, int t, int c, int dv, int a, int b, int d, float v, const void *blob, int nblob);
static void qt_rec_key(int t, int a)                    /* REST (1), TIE (2) or RATCHET (3) pressed: put in, and said with the step's number */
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
static int laning(int t) { return t < FD_NT && P.t[t].seq == SQ_LANES && P.t[t].type == TY_KIT; }     /* (a strip has no lanes of pads: 255) */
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
static const fd_dev *seq_dev(int t) { return c_tumbling(t) ? dev_tumble() : laning(t) ? lanes_dev() : dev_of(t, DV_SEQ); }

/* A kit's sound as the wheel finds it: the chosen pad's device, a sampler or a drum synth, with one page more, PAD,
 * which is the pad's own strip (docs/M6-PLAN.md, stage 5). Its level and its pan are the device's own values. Its
 * sends, where it joins the track's effects and its choke group are the pad's routing (core/devices.c, STRIP), kept
 * with the pad whatever it holds: those four are numbered from KP here, their knobs' target is DV_STRIP, and they
 * reach the engine as a page's do, by the routing's own id */
#define KP FD_NSYNV        /* (past every value a pad's device may have: an instrument from outside has up to 128, device.h) */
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
enum { ZP = 60, ZPG = ZP + ZF_N, ZP_END = ZPG + ZG_N };
static const char *zone_note(int n)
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
static float zone_get(int t, int id)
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
static int is_zones(int t) { return P.t[t].type == TY_SYNTH && P.t[t].engine == EN_ZONES; }
/* STRUM on the Move: its own pages and one more, SHAPE, to edit the chord's shape as the page's neck does (review E8):
 * a knob a string, its fret (X: left out, OPEN, 1 to 19), and SHAPE: YOURS while an edit is kept, FOUND to forget it.
 * Their ids are past STRUM's own (SHP); their target is DV_SHAPE, and no step can lock them */
enum { SHP = 80, SHP_KEEP = SHP + ST_NS, SHP_END };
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
enum { CRB = 64, CRB_N = 6 };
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
static int crp_slot(int id) { return (id - CRB) / 8; }
static int crp_get(int t, int id)                       /* the number as its knob holds it */
{
    const int s = crp_slot(id), i = (id - CRB) % 8;
    const int16_t v = s >= 0 && s < FD_NMFX ? P.t[t].mblob[s][2 + i] : 0;
    return i >= 4 ? v & 1 : v;
}
static int shape_chord(int t)                           /* the chord the strings follow now */
{
    float v[ST_VIEW];
    st_view(t, v);
    return (int)v[0] < 0 ? 0 : (int)v[0] % ST_NCHORD;
}
static float shape_get(int t, int id)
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
static int zone_key_of_name(const char *path)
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
enum { RT = 40, RT_OUT = RT, RT_NOTES, RT_MOUT, RT_MIN, RT_IN, RT_FROM, RT_MON, RT_N = 7 };     /* RT_FROM, RT_MON: where its input comes from and when it is heard (docs/M0-AUDIT.md 126); RT_IN is the older one knob for both, on no page now */
static const fd_dev *mix_dev(int t)
{
    static const char *const TO[FD_NT + 1] = { "MASTER", "TRACK 1", "TRACK 2", "TRACK 3", "TRACK 4", "TRACK 5", "TRACK 6", "TRACK 7", "TRACK 8" };
    static const char *const ALSO[FD_NT + 1] = { "NONE", "TRACK 1", "TRACK 2", "TRACK 3", "TRACK 4", "TRACK 5", "TRACK 6", "TRACK 7", "TRACK 8" };
    static const char *const CH[18] = { "OFF", "CH 1", "CH 2", "CH 3", "CH 4", "CH 5", "CH 6", "CH 7", "CH 8", "CH 9", "CH 10", "CH 11", "CH 12", "CH 13", "CH 14", "CH 15", "CH 16", "ALL" };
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
        par[MX_NP + 2] = (fd_param){ RT_MOUT, "Notes Out As MIDI", "MIDI OUT", K_CHOICE, 0, 16, 0, 0, 0, PIC_RT_MOUT, 0, CH };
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
static float route_get(int t, int id)
{
    const fd_track *k = &P.t[t];
    return id == RT_OUT ? (k->nomst ? m_route_first(k->outs) : 0) : id == RT_NOTES ? m_route_first(k->evs) : id == RT_MOUT ? k->mo : id == RT_MIN ? k->mi : id == RT_FROM ? k->afrom : id == RT_MON ? k->mon : k->ain;
}
/* the ROUTE command for one of them at a value: its two ports, whether it is made, and its channel or side */
static void route_ports(int t, int id, int v, int *a, int *b, int *make, float *n)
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
static const char *dev_say_at(int t, int dv)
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
static int sx_chain(int s, uint8_t *bx, int plist);
static void chain_fix(void)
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

static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
static void strum_say(int t);
static float clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }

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
static void track_select(int t);
static int cmd(int op, int t, int c, int a, int b, int d, float v);
static int fxopt_n(void);
static int fxo_kind(void);
static const char *sx_name(int s);
static int tools_sound(void);
static void sx_dev_copy(int s, int pl);
static void sx_dev_paste(int s, int pl);
static void e8sw_text(int row, char *out, int cap);
static void dev_copy(int place);
static void dev_paste(int place);
enum { BR_BACK, BR_DIR, BR_SOUND };                     /* a row of the sound browser (below) */
static void br_say(void);
static void sel_sync(void)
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
static void toast(const char *a, const char *b)
{
    if (g_hush)
        return;
    snprintf(C.toast[0], sizeof C.toast[0], "%s", a);
    snprintf(C.toast[1], sizeof C.toast[1], "%s", b ? b : "");
    C.toast_until = C.now + 1000u;
}

static void msg(const char *a, const char *b)            /* a message, shown and said */
{
    toast(a, b);
    say("%s %s", a, b ? b : "");
}
static void lo_refuse(const char *what, const char *why)  /* a gesture with no meaning among the returns: shown and said, as a track's refusals are (260) */
{
    toast(what, c_lo_on());
    say("%s %s. %s", what, c_lo_on(), why);
}
void c_lo_refuse(const char *what, const char *why) { lo_refuse(what, why); }     /* (the FM-1's, in the Move's words: U5, 328) */

/* What a press did, on the screen as it is in the voice (docs/M0-AUDIT.md 98): a step copied, pasted or cut and a page
 * turned to were only said. The same two lines every other result has; the voice keeps its own sentence */
static void shown(const char *what, int n, const char *did)
{
    if (g_hush)
        return;
    char a[20];
    snprintf(a, sizeof a, "%s %d", what, n);
    toast(a, did);
}

static void pop_text(const char *label, const char *num, const char *unit, float v)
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

static fd_reply R;                                      /* the last command's answer */
static const char *g_keep;                              /* the name of the step the next clip change begins; 0: it goes on */
static int g_keep_once;

/* a new copy of any kind replaces "Copy let go: the next step pastes once" waiting (273; the design session's answer, 275) */
static void cb_unarm(void) { C.cb_armed = 0, C.cb_hold = 0; }
static void keep(const char *what) { g_keep = what, g_keep_once = 0; }
static void keep_once(const char *what)
{
    if (!C.edit_open)
        g_keep = what, g_keep_once = 1;
}

static int cmdq(int op, int t, int c, int dv, int a, int b, int d, float v, const void *blob, int nblob)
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
static int g_heldby = -1, g_heldby_t;                   /* while a knob is turned: the macro that holds its value, else -1 (enc_turn); whose macro it is (295) */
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
static void refused(void)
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
static int clipx(int op, int t, int c, int a, int b, int d, float v)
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
static int clip(int op, int a, int b, int d, float v) { return clipx(op, c_lo(), c_lo_sel(c_lo()), a, b, d, v); }     /* (the lane owner's: a strip's too, 255) */
/* STRUM's shape (review E8): a string's fret set (v 0 X, 1 OPEN, 2.. fret 1..), or SHAPE turned to FOUND (forget the
 * one kept) or YOURS (keep the one found). Written into the track's data as the page writes it: the chord, tuning * 16
 * + capo, six frets; forgetting moves the last kept one into its place. One step of undo for the turn */
static int shape_set(int t, int id, int v)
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
static int cmd(int op, int t, int c, int a, int b, int d, float v)
{
    const char *const was = g_keep;
    int ok;
    g_keep = 0;
    ok = cmdq(op, t, c, -1, a, b, d, v, 0, 0);
    g_keep = was;
    if (!ok)
        refused();
    return ok;
}
/* a return's or the master's effect put in, replaced, moved, switched or taken out: one step of undo, as a track's effect is
 * (FC_STRIP_FX keeps one only when it is not sent continuing, and cmd() sends everything continuing: E1, docs/M0-AUDIT.md 301) */
static int sx_fx(int s, int op, int pl, float v)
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
static int param(int t, int dv, int id, float v, int step)
{
    const int clipval = dv == DV_SEQ && id >= CL_SPEED, ok = cmdq(FC_PARAM_SET, t, step >= 0 ? P.t[t].clip_sel : -1, dv, id, step, 0, v, 0, 0);
    if (ok && g_keep && (step >= 0 || clipval)) {
        if (g_keep_once)
            C.edit_open = 1;
        g_keep = 0;
    }
    return ok;
}

static int dbl(int *last, uint32_t *t, int i)           /* the second press of a double click on i */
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

static int held_page(void)                              /* Loop Mode: the page held, or -1 */
{
    int i;
    if (!c_loop_mode())
        return -1;
    for (i = 0; i < 16; i++)
        if (C.step[i].down && C.step[i].held)
            return i;
    return -1;
}

static void use_held(void)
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

static const fd_dev *sx_mac_dev(int s)                 /* a strip's MACROS as a device of pages, eight macros a page (248) */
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
static uint32_t sx_inst(int s, int dv)                  /* a strip's device, by its id: as a lock names it (257) */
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

/* ------------------------------------------------------------------ steps */
static int kit_pitch(void) { return 36 + (T()->pad_sel & (FD_NPAD - 1)); }

int c_step_on(int t, const fd_clip *c, int s)
{
    int idx[FD_CHORD], n = m_step_notes(c, s, idx), i;
    if (t >= FD_NT || P.t[t].type != TY_KIT)            /* (a strip's: as a synth's, 255) */
        return n > 0;
    for (i = 0; i < n; i++)
        if (c->n[idx[i]].pitch == 36 + (P.t[t].pad_sel & (FD_NPAD - 1)))
            return 1;
    return 0;
}

static int in_scope(const fd_note *n) { return LT()->type != TY_KIT || n->pitch == kit_pitch(); }

static void grow(int s)                                 /* a step went in: the clip reaches it (7.4) */
{
    const fd_clip *c = c_clip();
    const int page = s / 16, pages = page >= c->pages ? page + 1 : -1, len = page > m_clip_end(c) ? (page - c->la) * 16 + m_clip_tail(c) : -1;
    const int lo = c_lo();
    if (lo >= FD_NT) {                                  /* a strip's: its clip plays, as a track's (255) */
        if (Q.sx[lo - FD_NT].clip < 0 && Q.sx[lo - FD_NT].queued < 0)
            cmd(FC_LAUNCH, lo, c_lo_sel(lo), 2, 0, 0, 0);     /* (the track's launch on its address, 275) */
    } else if (Q.tr[C.trk].clip < 0 && Q.tr[C.trk].queued < 0)     /* a step into a stopped track: its clip plays */
        cmd(FC_LAUNCH, C.trk, T()->clip_sel, 2, 0, 0, 0);
    if (pages >= 0 || len >= 0)
        clip(FC_CLIP_SPAN, -1, len, pages, 0);
    if (page == C.spage[lo])
        C.ghost = 0;
}

static void set_last(const fd_clip *c, int s)
{
    int idx[FD_CHORD], n = m_step_notes(c, s, idx), i, k = 0;
    if (c_lo() >= FD_NT)                                /* (a strip's step has no pitch to remember: 256) */
        return;
    for (i = 0; i < n; i++)
        if (in_scope(&c->n[idx[i]]))
            C.last[C.trk][k] = c->n[idx[i]].pitch, C.lastv[C.trk][k] = c->n[idx[i]].vel, k++;
    if (k)
        C.nlast[C.trk] = (uint8_t)k;
}

int c_step_semis(int t, const fd_clip *c, int s, int pad)
{
    const fd_lock *l = m_lock_get(c, s, P.t[t].slot[pad & (FD_NPAD - 1)].sid, PS_PITCH);
    return l ? (int)lroundf(l->v) : 0;
}
/* a kit's pad on a step: so many semitones off its pitch, as a lock of the pad's own pitch; none: no lock */
static void step_semis(int s, int pad, int semis)
{
    const int t = C.trk, sid = (int)T()->slot[pad & (FD_NPAD - 1)].sid;
    if (semis) cmdq(FC_PARAM_SET, t, T()->clip_sel, -1, PS_PITCH, s, sid, (float)semis, 0, 0);
    else if (m_lock_get(c_clip(), s, (uint32_t)sid, PS_PITCH)) cmdq(FC_PARAM_UNLOCK, t, T()->clip_sel, -1, PS_PITCH, s, sid, 0, 0, 0);
}
static void last_default(void)
{
    const int t = C.trk;
    if (T()->type == TY_KIT) {                          /* the chosen pad, as hard and as far off its pitch as it was last struck (docs/M0-AUDIT.md 92) */
        const int same = C.nlast[t] == 1 && C.last[t][0] == kit_pitch();
        C.last[t][0] = (uint8_t)kit_pitch(), C.lastv[t][0] = (uint8_t)(same && C.lastv[t][0] ? C.lastv[t][0] : 100), C.nlast[t] = 1;
        if (!same)
            C.lastsemi[t] = 0;
    } else if (!C.nlast[t]) {
        C.last[t][0] = (uint8_t)clampi(36 + 12 * T()->oct + m_t_scale_pitch(T(), 0) + 12, 0, 127);
        C.lastv[t][0] = 100, C.nlast[t] = 1;
    }
}

static void step_fill(int s, const uint8_t *pitch, const uint8_t *vel, int n)
{
    int i;
    for (i = 0; i < n; i++)                             /* a step with nothing on it takes the track's own trig values first: the command's doing */
        clip(FC_NOTE_PUT, s, pitch[i], vel[i], 0);
    if (LT()->type == TY_KIT && n == 1)                  /* a kit's pad: at the pitch it was last struck at */
        step_semis(s, pitch[0] - 36, C.last[C.trk][0] == pitch[0] ? C.lastsemi[C.trk] : 0);
    grow(s);
}

/* a click on a step with notes: cleared, its values and its locks with it. A kit's step is its chosen pad's: the pad's
 * note and the pad's own locks, by the command the page's click sends (cmd.c, FC_NOTE_TOGGLE; docs/M0-AUDIT.md 171) */
static void step_unfill(int s)
{
    if (LT()->type != TY_KIT)                           /* (a strip's: as a synth's, 256) */
        clip(FC_STEP_CLEAR, s, 0, 0, 0);
    else if (c_step_on(C.trk, c_clip(), s))
        clip(FC_NOTE_TOGGLE, s, kit_pitch(), 0, 0);
}

static float trig_get(const fd_clip *c, int s, int id)
{
    int idx[FD_CHORD];
    const int n = m_step_notes(c, s, idx);
    fd_trig tg;
    const fd_trig *g = m_trig_eff(LT(), c, s, &tg);     /* (a kit under LANES: the chosen pad's; a strip's as a synth's, 257) */
    switch (id) {
    case TG_MICRO: return n ? c->n[idx[0]].micro : 0;
    case TG_RATCH: return g->ratch;
    case TG_CHANCE: return g->chance;
    case TG_COND: return g->cond;
    case TG_FUNC: return g->func;
    case TG_AMOUNT: return g->amt;
    case TG_LENGTH: return n ? c->n[idx[0]].len : LT()->deflen;
    default: return (g->flags & TF_SLIDE) != 0;
    }
}

static void trig_set(int s, int id, int v)
{
    const fd_clip *c = c_clip();
    int i;
    switch (id) {
    case TG_MICRO:
    case TG_LENGTH:
        for (i = 0; i < c->nn; i++)
            if (c->n[i].step == s && in_scope(&c->n[i]))
                clip(FC_NOTE_EDIT, s, c->n[i].pitch, id == TG_MICRO ? 3 : 1, (float)v);
        break;
    case TG_RATCH: clip(FC_TRIG_SET, s, 2, v, 0); break;
    case TG_CHANCE: clip(FC_TRIG_SET, s, 0, v, 0); break;
    case TG_COND: clip(FC_TRIG_SET, s, 1, v, 0); break;
    case TG_FUNC: clip(FC_TRIG_SET, s, 3, v, 0); break;
    case TG_AMOUNT: clip(FC_TRIG_SET, s, 4, v, 0); break;
    default: clip(FC_TRIG_SET, s, 5, v != 0, 0); break;
    }
}

const char *c_idle(const fd_target *g, const char **why)
{
    if (g->track < 0 || g->track >= FD_NT)              /* a strip's macro (FD_NT + s, 248): no track's to read; never idle (258) */
        return 0;
    const fd_track *tr = &P.t[g->track];
    const fd_slot *sl = &tr->slot[m_cur_slot(tr)], *ps = &tr->slot[tr->type == TY_KIT ? tr->pad_sel & (FD_NPAD - 1) : 0];     /* the chosen layer's device; the pad's own place, which keeps its routing */
    const char *w = 0, *s = 0;
    if (g->trig)
        ;
    else if (g->dv == DV_ZONE) {                        /* ZONES with no zones: nothing to set yet (second reader 147) */
        if (!tr->nzone) w = "NO ZONES", s = "There are no zones yet: press the front to add a sound";
    } else if (g->dv == DV_CRP) {                      /* CHORALROOT's numbers: each belongs to a perform mode */
        const int sl = crp_slot(g->p->id), i = (g->p->id - CRB) % 8, pf = sl >= 0 && sl < FD_NMFX ? (int)lroundf(tr->mfxp[sl][9]) : 0;
        static const uint8_t uses[CRB_N] = { 1 << 2, 1 << 3 | 1 << 4, 1 << 4, 1 << 4, 1 << 3, 1 << 3 | 1 << 4 };     /* SLOP 2, ARP 3, PATTERN 4 */
        static const char *const why[CRB_N] = { "AMOUNT is SLOP's: how uneven", "SWING is ARP's and PATTERN's", "PATTERN is the PATTERN mode's", "ROTATE is the PATTERN mode's",
                                                "HOLD is ARP's: it goes on with no key down", "RETRIG is ARP's and PATTERN's: a new root starts it again" };
        if (i >= 0 && i < CRB_N && !(uses[i] >> pf & 1)) w = "NOT USED", s = why[i];
    } else if (g->dv == DV_SHAPE) {                    /* STRUM's shape: there must be a chord, and the string */
        if (!shape_chord(g->track)) w = "NO CHORD", s = "The strings are open: choose a chord first";
        else if (g->p->id < SHP_KEEP && g->p->id - SHP >= st_strings((int)lroundf(tr->synth[ST_TUNING]))) w = "NO STRING", s = "The bass has four strings";
        else if (g->p->id == SHP_KEEP && st_edited(tr->sblob, tr->synth, shape_chord(g->track)) < 0) w = "FOUND", s = "Turn a string's fret to make the shape yours";
    } else if (g->dv == DV_STRIP) {
        const int mode = (int)(ps->strip[PS_MODE] + 0.5f);
        if (g->p->id == KP + PS_FX) {                   /* how much goes into the effects: there must be effects, and the pad must enter them */
            if (!m_insert_n(tr)) w = "NO EFFECTS", s = "The track has no effects";
            else if ((int)(ps->strip[PS_ENTRY] + 0.5f) >= m_insert_n(tr)) w = "DRY", s = "The pad goes past the effects";
        } else if (g->p->id >= KP + PS_MODE && m_lay_n(tr, tr->pad_sel & (FD_NPAD - 1)) < 2)       /* how its layers share a hit: there must be more than one */
            w = "1 LAYER", s = "The pad has one layer";
        else if (g->p->id == KP + PS_MORPH && mode != PM_MORPH) w = FD_PM_NAME[mode % PM_N], s = "Morph is for Morph mode";
        else if (g->p->id == KP + PS_FADE && mode != PM_VEL) w = FD_PM_NAME[mode % PM_N], s = "Fade is for Velocity mode";
        else if (g->p->id == KP + PS_NOREP && mode != PM_RANDOM) w = FD_PM_NAME[mode % PM_N], s = "No repeat is for Random mode";
    } else if (g->dv == DV_SOUND && (tr->type == TY_SAMPLER || (tr->type == TY_KIT && sl->src == SRC_SAMPLE))) {
        const int classic = sl->p[SM_MODE] > 0.5f;
        switch (g->p->id) {
        case SM_CUT: case SM_RES:
            if (sl->p[SM_FILT] < 0.5f) w = "FILTER OFF", s = "The filter is off";
            break;
        case SM_LOOP: case SM_LSTART: case SM_LEND:
            if (!classic) w = "1-SHOT", s = "The loop is for Classic mode";
            else if (g->p->id != SM_LOOP && sl->p[SM_LOOP] < 0.5f) w = "LOOP OFF", s = "The loop is off";
            break;
        case SM_ATT: case SM_DEC: case SM_SUS: case SM_REL:
            if (!classic) w = "1-SHOT", s = "The envelope is for Classic mode";
            break;
        case SM_FIN: case SM_FOUT:
            if (classic) w = "CLASSIC", s = "The fades are for 1-Shot mode";
            break;
        default: break;
        }
    }
    if (why)
        *why = s;
    return w;
}
float c_target_get(const fd_target *g)
{
    int hs[16];
    const int nh = c_held_steps(hs);
    if (g->dv == DV_MACRO)
        return m_mm(&P, g->track)->mac[g->p->id & (FD_NMAC - 1)];     /* (a track's, or a strip's: 248) */
    if (g->dv == DV_STRIP) {
        const fd_slot *ps = &P.t[g->track].slot[P.t[g->track].pad_sel & (FD_NPAD - 1)];
        const fd_lock *l = nh ? m_lock_get(c_clip(), hs[0], ps->sid, g->p->id - KP) : 0;      /* a held step's lock on it */
        return l ? l->v : ps->strip[(g->p->id - KP) % PS_NP];
    }
    if (g->dv == DV_ROUTE)
        return route_get(g->track, g->p->id);
    if (g->dv == DV_ZONE)
        return zone_get(g->track, g->p->id);
    if (g->dv == DV_SHAPE)
        return shape_get(g->track, g->p->id);
    if (g->dv == DV_CRP)
        return (float)crp_get(g->track, g->p->id);
    if (nh && g->trig)
        return trig_get(c_clip(), hs[0], g->p->id);
    if (nh && c_lo() >= FD_NT) {                        /* a strip's page: the held step's lock in the strip's clip, by its device's id, as a track's shows its own (238; 270) */
        const fd_lock *l = m_lock_get(c_clip(), hs[0], sx_inst(c_lo() - FD_NT, g->dv), g->p->id);
        return l ? l->v : dev_get(g->track, g->dv, g->p->id);
    }
    if (nh) {
        const int slot = DV_INS_SLOT(g->dv);           /* a lock is on a device: the track's sound, or the effect in that place */
        const fd_lock *l = m_lock_get(c_clip(), hs[0], slot >= 0 ? P.t[g->track].id_ins[slot] : DV_MFX_SLOT(g->dv) >= 0 ? P.t[g->track].id_mfx[DV_MFX_SLOT(g->dv)] : g->dv == DV_MIX ? P.t[g->track].id_mix : m_src_inst(&P.t[g->track], m_cur_slot(&P.t[g->track])), g->p->id);     /* (its MIX's too, 262) */
        if (l)
            return l->v;
    }
    if (g->d == dev_tumble())                           /* TUMBLE's shape: the sequencer's own values */
        return P.t[g->track].seqp[g->p->id % TB_NP];
    if (g->dv == DV_SEQ && g->p->id >= LN_LEN) {        /* the chosen pad's lane: 0 is "as the clip has it" */
        const fd_lane *l = &c_clip()->lane[P.t[g->track].pad_sel & (FD_NLANE - 1)];
        return g->p->id == LN_LEN ? l->len : g->p->id == LN_SPEED ? l->speed : l->dir;
    }
    return dev_get(g->track, g->dv, g->p->id);
}

/* the edits a held step takes from Volume, the wheel, Plus / Minus and Left / Right (7.2). what: 0 velocity,
 * 1 length, 2 pitch, 3 micro */
static void edit_steps(const int *hs, int nh, int what, int d)
{
    static const char *const NAME[4] = { "VELOCITY", "LENGTH", "NOTE", "MICRO" };
    const fd_clip *c = c_clip();
    char num[16] = "-", unit[8] = "", nm[8];
    float bar = 0;
    int i, j, k, first = 1;
    if (what == 2 && LT()->type == TY_KIT)
        return;
    if (c_lo() >= FD_NT && (what == 0 || what == 2)) {  /* a strip's step plays no note: it has no pitch and no velocity to change (257) */
        lo_refuse(what ? "NO NOTE" : "NO VELOCITY", what ? "Its steps play no notes to move" : "Its steps play no notes to strike");
        return;
    }
    keep_once(NAME[what]);
    for (k = 0; k < nh; k++) {                          /* each note by itself, to what it becomes */
        int at[FD_CHORD], m = 0;
        for (i = 0; i < c->nn && m < FD_CHORD; i++)
            if (c->n[i].step == hs[k] && in_scope(&c->n[i]))
                at[m++] = i;
        if (what == 2)                                  /* pitches move from the far end, so that no note lands on one still to move */
            for (i = 1; i < m; i++)
                for (j = i; j > 0 && (d > 0 ? c->n[at[j]].pitch > c->n[at[j - 1]].pitch : c->n[at[j]].pitch < c->n[at[j - 1]].pitch); j--) {
                    const int w = at[j];
                    at[j] = at[j - 1], at[j - 1] = w;
                }
        for (i = 0; i < m; i++) {
            const fd_note *n = &c->n[at[i]];
            const int to = what == 0 ? clampi(n->vel + d, 1, 127) : what == 1 ? clampi(n->len + d, 3, 64 * FD_SUB)
                           : what == 2 ? clampi(n->pitch + d, 0, 127) : clampi(n->micro + d, -23, 23);
            clip(FC_NOTE_EDIT, hs[k], n->pitch, what == 3 ? 3 : what, (float)to);
        }
    }
    for (k = 0; k < nh; k++)
        for (i = 0; i < c->nn; i++) {
            const fd_note *n = &c->n[i];
            if (n->step != hs[k] || !in_scope(n))
                continue;
            if (!first)
                continue;
            first = 0;
            if (what == 0) snprintf(num, sizeof num, "%d", n->vel), bar = (float)n->vel / 127.0f;
            else if (what == 1) {
                if (n->len % FD_SUB == 0) snprintf(num, sizeof num, "%d", n->len / FD_SUB);
                else snprintf(num, sizeof num, "%.2f", (double)n->len / FD_SUB);
                strcpy(unit, "STEPS"), bar = (float)n->len / (16.0f * FD_SUB);
            } else if (what == 2) m_note_name(n->pitch, nm), snprintf(num, sizeof num, "%s", nm), bar = (float)n->pitch / 127.0f;
            else snprintf(num, sizeof num, "%+d", n->micro), strcpy(unit, "/384"), bar = (float)(n->micro + 23) / 46.0f;
        }
    if (first)
        return;
    pop_text(NAME[what], num, unit, clampf(bar, 0, 1));
    say("%s: %s %s", what == 0 ? "Velocity" : what == 1 ? "Length" : what == 2 ? "Note" : "Micro timing", num,
        what == 1 ? "steps" : "");
    if (nh)
        set_last(c, hs[0]);
}

/* ------------------------------------------------------------------ the pads' notes (6.3) */
int c_pad_pitch(int t, int pad)
{
    static const int8_t WHITE[8] = { 0, 2, 4, 5, 7, 9, 11, 12 }, BLACK[8] = { -1, 1, 3, -1, 6, 8, 10, -1 };
    const fd_track *k = &P.t[t];
    const int r = pad / 8, c = pad % 8;
    int p;
    if (k->type == TY_AUDIO)                            /* .. and no notes: its pads have no job until Sampling Mode gives them one */
        return -1;
    if (k->type == TY_KIT) {                            /* (docs/M0-AUDIT.md 50) */
        if (m_kit_both(k))                              /* every pad a pad: bank 1 on the left, bank 2 on the right */
            return 36 + (c < 4 ? 0 : 16) + r * 4 + (c & 3);
        return c < 4 ? 36 + (k->pad_sel & 16) + r * 4 + c : 36 + (k->pad_sel & (FD_NPAD - 1));     /* the chosen pad's bank, and that pad at sixteen strengths */
    }
    if (k->layout == LY_STRUM && k->type == TY_SYNTH && k->engine == EN_STRUM)        /* STRUM's strings: the bottom row; the rows above are its chords (c_strum_pad) */
        return r ? -1 : c == 0 ? STP_MUTE : c == 7 ? STP_ALL : STP_S1 + c - 1;
    switch (k->layout) {
    case LY_CHROM: p = 36 + 12 * k->oct + m_t_root(k) + c + 5 * r; break;
    case LY_KEYS:
        if ((r & 1) && BLACK[c] < 0)
            return -1;
        p = 48 + 12 * k->oct + 12 * (r / 2) + ((r & 1) ? BLACK[c] : WHITE[c]);
        break;
    case LY_OCT4: p = 36 + 12 * k->oct + 12 * r + m_t_scale_pitch(k, c); break;      /* a row an octave of the scale */
    default: p = 36 + 12 * k->oct + m_t_scale_pitch(k, c + 3 * r); break;
    }
    return p < 0 || p > 127 ? -1 : p;
}

/* STRUM's chord pads (docs/DEVICES-PLAN.md 5.4): the three rows above the strings, the scale's seven degrees across.
 * The lowest row each degree's own triad (major, minor or diminished, as the scale has it), the next its seventh, the
 * top a sus (a fourth where the scale's fourth above is perfect, else a second). The eighth column: OPEN strings,
 * CAPO down, CAPO up. A CHORD value, or SPAD_OPEN, SPAD_DOWN, SPAD_UP; -1: not one of them */
int c_strum_pad(int t, int pad)
{
    const fd_track *k = &P.t[t];
    const int r = pad / 8, c = pad % 8;
    if (k->type != TY_SYNTH || k->engine != EN_STRUM || k->layout != LY_STRUM || r < 1 || r > 3)
        return -1;
    if (c == 7)
        return r == 1 ? SPAD_OPEN : r == 2 ? SPAD_DOWN : SPAD_UP;
    {
        const int p0 = m_t_scale_pitch(k, c), third = m_t_scale_pitch(k, c + 2) - p0, fifth = m_t_scale_pitch(k, c + 4) - p0;
        const int four = m_t_scale_pitch(k, c + 3) - p0, sev = m_t_scale_pitch(k, c + 6) - p0;
        const int minor = third == 3, dim = minor && fifth == 6;
        const int col = r == 1 ? (dim ? STC_DIM : minor ? STC_MIN : STC_MAJ)
                      : r == 2 ? (dim ? STC_M7B5 : minor ? STC_MIN7 : sev == 11 ? STC_MAJ7 : STC_7)
                      : four == 5 ? STC_SUS4 : STC_SUS2;
        return st_chord(p0, col);
    }
}

/* ------------------------------------------------------------------ the clipboard (7.7) */
/* A kit (the owner's, docs/M0-AUDIT.md 164: "on both move and the GUI it should take only the pad"): a step is copied,
 * cut and pasted for the chosen pad alone, as the page does it (web/js/view.js, stepsTake, stepsCut, stepsPut). The
 * pad's note and its own locks are the pad's; the step's values (chance, ratchet and the rest) are every pad's on
 * that step, so they come along and go only where no other pad has a note there.
 * pad_owns: that device is the pad's own: what it holds, its routing, one of its layers */
static int pad_owns(const fd_track *k, int pad, uint32_t inst)
{
    return m_inst_pad(k, inst) == pad;
}

static int pad_others(const fd_clip *c, int s, int pitch)   /* another pad has a note on that step */
{
    int i;
    for (i = 0; i < c->nn; i++)
        if (c->n[i].step == s && c->n[i].pitch != pitch)
            return 1;
    return 0;
}

/* the chosen pad's own off a step: all of the step when nobody else is on it. -> another pad is */
static int pad_off(int s)
{
    const fd_clip *c = c_clip();
    const int pad = T()->pad_sel & (FD_NPAD - 1), pitch = kit_pitch();
    uint32_t done[8];
    int i, j, nd = 0;
    if (!pad_others(c, s, pitch)) {
        clip(FC_STEP_CLEAR, s, 0, 0, 0);
        return 0;
    }
    for (i = 0; i < c->nl; i++) {                       /* its devices with a lock there, found before anything is taken off */
        if (c->l[i].step != s || !pad_owns(T(), pad, c->l[i].inst))
            continue;
        for (j = 0; j < nd && done[j] != c->l[i].inst; j++)
            ;
        if (j == nd && nd < 8)
            done[nd++] = c->l[i].inst;
    }
    for (i = 0; i < c->nn && !(c->n[i].step == s && c->n[i].pitch == pitch); i++)
        ;
    if (i < c->nn)
        clip(FC_NOTE_DEL, s, pitch, 0, 0);
    for (j = 0; j < nd; j++)                            /* every lock that device has on the step */
        clip(FC_PARAM_UNLOCK, -1, s, (int)done[j], 0);
    return 1;
}

static void cb_take(const fd_clip *c, int s, cb_step *o)
{
    int i;
    memset(o, 0, sizeof *o);
    o->pad = -1;
    o->trig = c->t[s];
    for (i = 0; i < c->nn && o->n < FD_CHORD; i++)
        if (c->n[i].step == s)
            o->note[o->n++] = c->n[i];
    for (i = 0; i < c->nl && o->nl < 8; i++)
        if (c->l[i].step == s)
            o->lock[o->nl++] = c->l[i];
    o->has = 1;
}

static void cb_take_here(const fd_clip *c, int s, cb_step *o)   /* as the track has it: a kit's for the chosen pad alone */
{
    const int pad = LT()->pad_sel & (FD_NPAD - 1);
    int i;
    if (LT()->type != TY_KIT) {                         /* (a strip's: as a synth's, 255) */
        cb_take(c, s, o);
        return;
    }
    memset(o, 0, sizeof *o);
    o->pad = (int8_t)pad;
    o->trig = c->t[s];
    for (i = 0; i < c->nn && !o->n; i++)
        if (c->n[i].step == s && c->n[i].pitch == kit_pitch())
            o->note[o->n++] = c->n[i];
    for (i = 0; i < c->nl && o->nl < 8; i++)
        if (c->l[i].step == s && pad_owns(T(), pad, c->l[i].inst))
            o->lock[o->nl++] = c->l[i];
    o->has = 1;
}

static void cb_trig(int s, const fd_trig *g)
{
    clip(FC_TRIG_SET, s, 0, g->chance, 0);
    clip(FC_TRIG_SET, s, 1, g->cond, 0);
    clip(FC_TRIG_SET, s, 2, g->ratch, 0);
    clip(FC_TRIG_SET, s, 3, g->func, 0);
    clip(FC_TRIG_SET, s, 4, g->amt, 0);
    clip(FC_TRIG_SET, s, 5, (g->flags & TF_SLIDE) != 0, 0);
    clip(FC_TRIG_SET, s, 6, (g->flags & TF_MUTE) != 0, 0);
}

static int g_dropped;                                   /* locks a paste could not carry (261) */
static void cb_put(int s, const cb_step *o)
{
    int i;
    if (o->pad >= 0 && LT()->type == TY_KIT) {          /* taken for a pad: onto the chosen pad, the others on the step left alone */
        const int others = pad_off(s), same = (T()->pad_sel & (FD_NPAD - 1)) == o->pad;
        if (o->n) {
            clip(FC_NOTE_PUT, s, kit_pitch(), o->note[0].vel, (float)o->note[0].len);
            if (o->note[0].micro)
                clip(FC_NOTE_EDIT, s, kit_pitch(), 3, (float)o->note[0].micro);
            if (!others)
                cb_trig(s, &o->trig);
        }
        for (i = 0; same && i < o->nl; i++) {          /* its locks name that pad's devices: only onto the pad they were taken from; on another kit, the same kind's (261) */
            uint32_t in;
            int pa;
            if (!r_lock_carry(&P, C.cb_clip / FD_NC, c_lo(), o->lock[i].inst, o->lock[i].param, &in, &pa)
                || !cmdq(FC_PARAM_SET, c_lo(), c_lo_sel(c_lo()), -1, pa, s, (int)in, o->lock[i].v, 0, 0))
                g_dropped++;
        }
        grow(s);
        return;
    }
    if (!clip(FC_STEP_CLEAR, s, 0, 0, 0) && g_hush)
        return;                                         /* (refused: nothing more of the step: 465) */
    for (i = 0; i < o->n; i++) {
        clip(FC_NOTE_PUT, s, o->note[i].pitch, o->note[i].vel, (float)o->note[i].len);
        if (o->note[i].micro)
            clip(FC_NOTE_EDIT, s, o->note[i].pitch, 3, (float)o->note[i].micro);
    }
    cb_trig(s, &o->trig);                               /* after the notes: the first of them gave the step the track's own */
    for (i = 0; i < o->nl; i++) {                       /* a lock: onto the same kind of device on the lane owner it is pasted to, or dropped (261) */
        uint32_t in;
        int pa;
        if (!r_lock_carry(&P, C.cb_clip / FD_NC, c_lo(), o->lock[i].inst, o->lock[i].param, &in, &pa)
            || !cmdq(FC_PARAM_SET, c_lo(), c_lo_sel(c_lo()), -1, pa, s, (int)in, o->lock[i].v, 0, 0))     /* (the lane owner's: a strip's too, 255) */
            g_dropped++;
    }
    grow(s);
}

static void cb_paste(int s)
{
    int i;
    if (!C.cb_n)
        return;
    keep_once("PASTE");
    g_dropped = 0;
    for (i = 0; i < C.cb_n && !g_hush; i++)
        if (s + C.cb[i].off < FD_NS && s + C.cb[i].off >= 0)
            cb_put(s + C.cb[i].off, &C.cb[i]);
    if (g_hush)                                         /* refused: said once, nothing pasted said, and Copy still armed (465) */
        return;
    if (g_dropped) {                                    /* locks whose kind of device the target has not: said, and counted (261) */
        char a[20], b[24];
        snprintf(a, sizeof a, "STEP %d PASTED", s % 16 + 1);
        snprintf(b, sizeof b, "%d LOCK%s DROPPED", g_dropped, g_dropped == 1 ? "" : "S");
        toast(a, b);
        say("Step %d pasted, %d lock%s dropped", s % 16 + 1, g_dropped, g_dropped == 1 ? "" : "s");
    } else {
        say("Step %d pasted", s % 16 + 1);
        shown("STEP", s % 16 + 1, "PASTED");
    }
    C.edit_open = 0;
    C.cb_armed = 0;                                     /* any paste uses up "Copy let go: the next step pastes once" (273): it never waits on to paste over a
                                                           step pressed much later, on another track or return */
}

static void marks_clear(void)
{
    memset(C.cb_mark, 0, sizeof C.cb_mark);
    C.cb_armed = 0;
}

static void step_copy(int s)
{
    const fd_clip *c = c_clip();
    if (LT()->type == TY_KIT ? !c_step_on(C.trk, c, s) : !m_step_any(c, s)) {     /* an empty step (a kit: the chosen pad's): the clipboard pasted there */
        cb_paste(s);
        return;
    }
    if (!C.cb_hold) {                                   /* the first of this hold: a new group */
        C.cb_n = 0;
        marks_clear();
        C.cb_hold = 1;
    }
    if (C.cb_n < 16) {
        cb_take_here(c, s, &C.cb[C.cb_n]);
        C.cb[C.cb_n].off = (int8_t)(C.cb_n ? s - C.cb_trk : 0);
        if (!C.cb_n)
            C.cb_trk = s;
        C.cb_n++;
        C.cb_mark[s / 32] |= 1u << (s % 32);
        C.cb_clip = c_lo() * FD_NC + c_lo_sel(c_lo());     /* (the lane owner's: a strip's at FD_NT + s, 256) */
    }
    say("Step %d copied", s % 16 + 1);
    shown("STEP", s % 16 + 1, "COPIED");
}

static void step_delete(int s)
{
    const fd_clip *c = c_clip();
    if (C.cb_cut) {                                     /* right after a cut: pasted here, over what was on it */
        cb_paste(s);
        C.cb_cut = 0;
        return;
    }
    if (LT()->type == TY_KIT ? !c_step_on(C.trk, c, s) : !m_step_any(c, s)) {
        cb_paste(s);
        return;
    }
    keep_once("CUT STEP");
    marks_clear();
    cb_take_here(c, s, &C.cb[0]);
    C.cb[0].off = 0, C.cb_n = 1, C.cb_trk = s;
    C.cb_clip = c_lo() * FD_NC + c_lo_sel(c_lo());     /* (whose: where its locks' devices are, 261) */
    if (LT()->type == TY_KIT)                           /* the pad's own: the other pads on the step keep theirs */
        pad_off(s);
    else
        clip(FC_STEP_CLEAR, s, 0, 0, 0);
    C.cb_cut = 1;
    C.edit_open = 0;
    say("Step %d cut", s % 16 + 1);
    shown("STEP", s % 16 + 1, "CUT");
}

/* ------------------------------------------------------------------ mappings and macros on the knobs (docs/M0-AUDIT.md 80, 99)
 * What the page does with a drag from a source onto a knob, the Move does with a view: a source is chosen (a random
 * one of the device's, something the hand does, one of the kit's macros), and while the view is up each knob sets how
 * far its value follows that source instead of setting the value. A press of the wheel is the next source */
/* whose mappings a knob's target is under: its track's, or FD_NT + s for a strip's device, MACROS or modulator (248) */
static int g_owner(const fd_target *g)
{
    const int s = DV_RET_BUS(g->dv) >= 0 ? DV_RET_BUS(g->dv) : DV_SFX_S(g->dv) >= 0 ? DV_SFX_S(g->dv) : DV_SMIX_S(g->dv) >= 0 ? DV_SMIX_S(g->dv) : DV_SMOD_S(g->dv);
    return s >= 0 ? FD_NT + s : g->dv == DV_MACRO && g->track >= FD_NT ? g->track : g->track;
}
int c_tgt_owner(const fd_target *g) { return g_owner(g); }
int c_mm_owner(void) { return c_sx_strip() >= 0 ? FD_NT + c_sx_strip() : C.trk; }
/* the device a knob's target is of, and the value, as a mapping names them; 0: none a mapping can name */
static uint32_t map_inst(const fd_target *g, int *param, int layer)
{
    const fd_track *k = &P.t[g->track < FD_NT ? g->track : 0];
    const int slot = DV_INS_SLOT(g->dv), s = g_owner(g) - FD_NT;
    *param = g->p->id;
    if (g->trig || (g->p->kind != K_CONT && layer != ML_MAC))  /* a macro takes a value that moves in steps too, as the page's does (7.4) */
        return 0;
    if (g->p->kind != K_CONT && !(g->p->max > g->p->min))
        return 0;
    if (s >= 0 && s < 3) {                              /* a strip's: its effects, its MIX, its modulators (248) */
        if (DV_RET_BUS(g->dv) >= 0) return P.id_fx[s];
        if (DV_SFX_S(g->dv) >= 0) return P.xid[s][DV_SFX_I(g->dv)];
        if (DV_SMIX_S(g->dv) >= 0) return SX_MIX_INST(s);
        if (DV_SMOD_S(g->dv) >= 0) return P.sxm[s].id_mod[DV_SMOD_I(g->dv)];
        return 0;
    }
    if (DV_MFX_SLOT(g->dv) >= 0)                        /* a MIDI effect's values: any source's to move (docs/DEVICES-PLAN.md 1.2, 1.3; review B6) */
        return k->id_mfx[DV_MFX_SLOT(g->dv)];
    if (DV_MOD_SLOT(g->dv) >= 0)                        /* .. and a modulator's: another's, one below it (the engine says so if not), or any other source's */
        return k->id_mod[DV_MOD_SLOT(g->dv)];
    if (g->dv == DV_STRIP) {
        *param = g->p->id - KP;
        return k->slot[k->pad_sel & (FD_NPAD - 1)].sid;
    }
    if (g->dv == DV_SOUND) return k->type == TY_KIT ? k->slot[m_cur_slot(k)].id : k->id_src;
    if (slot >= 0) return k->id_ins[slot];
    if (g->dv == DV_MIX) return k->id_mix;
    return 0;
}
/* the macro that holds a knob's value, or -1 */
int c_mac_held(const fd_target *g)
{
    int param;
    const uint32_t inst = g->p ? map_inst(g, &param, ML_MAC) : 0;
    const fd_map *m = inst ? (g_owner(g) >= FD_NT ? mm_map_held(m_mm(&P, g_owner(g)), inst, param) : m_map_held(&P.t[g->track], inst, param)) : 0;
    return m ? m->src : -1;
}
/* a knob's value as it is heard now, where a modulator moves it (review B5: its light shows that; docs/DEVICES-PLAN.md
 * 7.2: its pictures too): the engine's d_live_at for the sound (an instrument's newest voice, a pad's), an effect, a
 * MIDI effect, a modulator and the mix; a pad's strip with what the track's modulators add to it */
static int live_dv(int dv) { return dv == DV_SOUND || dv == DV_MIX || DV_INS_SLOT(dv) >= 0 || DV_MFX_SLOT(dv) >= 0 || DV_MOD_SLOT(dv) >= 0; }
float c_target_live(const fd_target *g)
{
    float v = c_target_get(g), a[256];
    int param;
    uint32_t inst;
    if (live_dv(g->dv))
        return d_live_at(g->track, g->dv, g->p->id);
    if (DV_SMIX_S(g->dv) >= 0)                          /* a strip's MIX, and its effects: as they play, its clip's locks over them, as a track's (239) */
        return x_smix_now(DV_SMIX_S(g->dv), g->p->id);
    if (DV_SFX_S(g->dv) >= 0)
        return x_ins_now(FD_PT_STRIP(DV_SFX_S(g->dv)), DV_SFX_I(g->dv))[g->p->id & (FD_INSP - 1)];
    if (DV_RET_BUS(g->dv) >= 0)
        return x_ins_now(FD_PT_STRIP(DV_RET_BUS(g->dv)), 0)[g->p->id & (FD_INSP - 1)];
    if (g->p->kind != K_CONT || !(inst = map_inst(g, &param, ML_MOD)) || param < 0 || param >= 256)
        return v;
    a[param] = v;
    if (!md_mod(g_owner(g), inst, a, param + 1))
        return v;
    return a[param] < 0 ? 0 : a[param] > 1 ? 1 : a[param];
}
#define MMO() m_mm(&P, c_mm_owner())                  /* (the chosen track's, or the strip's on whose page: 248) */
static int map_nsrc(int layer) { return layer == ML_MOD ? (mm_mod_n(MMO()) ? mm_mod_n(MMO()) : 1) : layer == ML_MAC ? (MMO()->nmac ? MMO()->nmac : 2) : layer == ML_EXP ? XS_N : FD_NRND; }
static void map_src_name(int layer, int src, char *out, int cap)
{
    if (layer == ML_MOD) snprintf(out, (size_t)cap, "%s %d", FD_MOD_NAME[MMO()->mod[src & (FD_NMOD - 1)] % MO_N], src + 1);
    else if (layer == ML_RND) snprintf(out, (size_t)cap, "RANDOM %d", src + 1);
    else if (layer == ML_EXP) snprintf(out, (size_t)cap, "%s", FD_XS_NAME[src % XS_N]);
    else if (MMO()->macname[src % FD_NMAC][0]) snprintf(out, (size_t)cap, "%.12s", MMO()->macname[src % FD_NMAC]);
    else snprintf(out, (size_t)cap, "MACRO %d", src + 1);
}
void c_map_title(char *out, int cap)
{
    char b[24];
    const int layer = C.mapv ? C.mapv - 1 : 0;
    map_src_name(layer, C.map_src[layer], b, sizeof b);
    snprintf(out, (size_t)cap, "FOLLOW: %s", b);
}
int c_map_amount(int enc, float *amt)
{
    const int layer = C.mapv - 1;
    const fd_map *m;
    fd_target g;
    uint32_t inst;
    int param;
    *amt = 0;
    if (!C.mapv || !c_target(enc, &g) || !(inst = map_inst(&g, &param, layer)))
        return 0;
    if (layer == ML_MOD) {                              /* a modulator's: one of up to four on the value, found by its slot */
        const int i = mm_map_find_mod(m_mm(&P, g_owner(&g)), inst, param, C.map_src[layer]);
        m = i >= 0 ? &m_mm(&P, g_owner(&g))->map[i] : 0;
    } else {
        const int i = mm_map_find(m_mm(&P, g_owner(&g)), inst, param, layer);
        m = i >= 0 ? &m_mm(&P, g_owner(&g))->map[i] : 0;
    }
    if (m && m->src == C.map_src[layer] && !(m->flags & MF_OFF))
        *amt = layer == ML_MAC ? m->b - m->a : m->a;
    return 1;
}
static const char *map_on(int t)                       /* what is being mapped on: the chosen device, or the strip's box (248) */
{
    const int o = c_mm_owner() - FD_NT;
    return o >= 0 ? (sxb_ok(o, C.sxsel[o]) ? sxb_dev(o, C.sxsel[o])->say : "Mix") : c_dev_say(t);
}
static void map_enter(int layer)
{
    const int t = C.trk;
    char b[24];
    if (c_mm_owner() >= FD_NT && layer == ML_EXP) {     /* (a strip: nothing plays it, so nothing for the hand to move: 248) */
        toast("NO EXPRESSION", c_mm_owner() >= FD_NT + 2 ? "ON THE MASTER" : "ON A RETURN");     /* (the owner's words, 260) */
        say("A return or the master has no expression: nothing plays it");
        return;
    }
    if (layer == ML_MAC && c_mm_owner() < FD_NT && T()->type == TY_EMPTY) {
        toast("EMPTY TRACK", "NO MACROS");
        say("An empty track has no macros");
        return;
    }
    C.mapv = layer + 1, C.trig_view = C.pads_view = C.tset = 0;
    if (c_mm_owner() < FD_NT) {                         /* (a track: into the chosen device; a strip: on the page it is in, 248) */
        C.indev[t] = 1;
        if (C.page[t][C.dev[t]] < 0)
            C.page[t][C.dev[t]] = 0;
    }
    C.map_src[layer] = clampi(C.map_src[layer], 0, map_nsrc(layer) - 1);
    map_src_name(layer, C.map_src[layer], b, sizeof b);
    if (layer == ML_MOD)
        say("Mapping %s. Go to a device and turn a knob: how far it moves that value. The wheel walks the devices; a press of it, the next modulator. Back ends it", b);
    else if (layer == ML_MAC)
        say("Mapping %s, on %s. Each knob sets how far its value follows the macro. The wheel walks the devices; a press of it, the next macro. Delete and a knob's touch lets a value go. Back ends it", b, map_on(t));
    else
        say("Mapping, %s. Each knob sets how far its value follows %s. Press the wheel for the next source. Delete and a knob's touch lets a value go. Back leaves", map_on(t), b);
}
static void map_next(int d)
{
    const int layer = C.mapv - 1, n = map_nsrc(layer);
    char b[24];
    C.map_src[layer] = ((C.map_src[layer] + d) % n + n) % n;
    map_src_name(layer, C.map_src[layer], b, sizeof b);
    say("%s", b);
}
static void map_turn(int i, int d)
{
    const int layer = C.mapv - 1, src = C.map_src[layer];
    fd_target g;
    uint32_t inst;
    int param;
    float cur, nv;
    char b[24], num[12];
    if (!c_target(i, &g))
        return;
    if (!(inst = map_inst(&g, &param, layer))) {
        toast("NOT ONE", "TO MAP");
        say("%s", layer == ML_MOD && g.dv == DV_SEQ ? "A modulator does not reach the sequencer" : g.dv == DV_ZONE ? "A zone's numbers cannot follow a source: ZONES' own values can" : g.dv == DV_SHAPE ? "A chord's shape cannot follow a source" : g.dv == DV_CRP ? "CHORALROOT's perform numbers cannot follow a source" : layer != ML_MAC && g.trig == 0 && g.p && g.p->kind != K_CONT ? "Only a macro takes a value that moves in steps" : "Only a value that turns smoothly can follow a source");
        return;
    }
    c_map_amount(i, &cur);
    if (layer == ML_MAC && g.p && g.p->kind != K_CONT && g.p->max > g.p->min) {
        /* a macro on a value that moves in steps (docs/DEVICES-PLAN.md 9.8): its depth is a span of steps, from where the
         * value stands to a far end the knob moves one step at a time (four clicks a step), both ends in its own words */
        const int mi = mm_map_find(m_mm(&P, g_owner(&g)), inst, param, ML_MAC);
        const fd_map *m = mi >= 0 ? &m_mm(&P, g_owner(&g))->map[mi] : 0;
        const int n = (int)lroundf(g.p->max - g.p->min);
        const float from = m && m->src == src ? m->a : (dev_get(g.track, g.dv, g.p->id) - g.p->min) / (float)n;
        const int f0 = (int)lroundf(from * (float)n);
        int k, far;
        char n0[16], n1[16], un[8], s0[64], s1[64], both[40];
        C.acc[i] += d;
        k = C.acc[i] / 4;
        C.acc[i] -= k * 4;
        if (!k)
            return;
        far = clampi(f0 + (int)lroundf(cur * (float)n) + k, 0, n);
        nv = (float)(far - f0) / (float)n;
        if (nv == cur || !cmd(FC_MAP, g_owner(&g), -1, param, layer + 16 * src, (int)inst, nv))
            return;
        map_src_name(layer, src, b, sizeof b);
        par_text(g.p, g.p->min + (float)f0, n0, un, s0), par_text(g.p, g.p->min + (float)far, n1, un, s1);
        snprintf(both, sizeof both, "%s>%s", n0, n1);
        pop_text(g.p->label, nv == 0 ? "OFF" : both, "", (float)far / (float)n);
        if (nv == 0) say("%s no longer follows %s", g.p->name, b);
        else say("%s follows %s from %s to %s", g.p->name, b, s0, s1);
        return;
    }
    nv = clampf(cur + (float)d * (c_shift() ? 0.005f : 0.02f), -1, 1);
    if (fabsf(nv) < 0.012f)
        nv = 0;
    if (nv == cur || !cmd(FC_MAP, g_owner(&g), -1, param, layer + 16 * src, (int)inst, nv))
        return;
    map_src_name(layer, src, b, sizeof b);
    snprintf(num, sizeof num, "%+d", (int)lroundf(nv * 100.0f));
    pop_text(g.p->label, num, "%", (nv + 1) / 2);
    if (nv == 0) say("%s no longer follows %s", g.p->name, b);
    else if (layer == ML_MOD) say("%s to %s, %d percent", b, g.p->name, (int)lroundf(nv * 100.0f));
    else say("%s follows %s by %d percent", g.p->name, b, (int)lroundf(nv * 100.0f));
}
static void map_drop(int i)                             /* Delete and a knob's touch: its value follows the source no longer */
{
    const int layer = C.mapv - 1, src = C.map_src[layer];
    fd_target g;
    uint32_t inst;
    int param;
    float cur;
    char b[24];
    if (!c_target(i, &g) || !(inst = map_inst(&g, &param, layer)) || !c_map_amount(i, &cur) || cur == 0)
        return;
    C.del.used = 1;
    if (!cmd(FC_MAP, g_owner(&g), -1, param, layer + 16 * src + 1024 * 4, (int)inst, 0))
        return;
    map_src_name(layer, src, b, sizeof b);
    toast(g.p->label, "LET GO");
    say("%s no longer follows %s", g.p->name, b);
}
/* how many macros the kit shows. One that goes takes with it what it held, which Undo does not bring back: so fewer
 * are refused while any of those to go holds a value, and the person is told to take the mappings off first */
static void mac_count(int n)
{
    fd_track *t = T();
    int i;
    n = clampi(n & ~1, 2, FD_NMAC);
    if (n == t->nmac) {
        say("%d macros, the %s", n, n == 2 ? "fewest" : "most");
        return;
    }
    for (i = 0; i < t->nmap && n < t->nmac; i++)
        if (t->map[i].layer == ML_MAC && t->map[i].src >= n) {
            toast("MACRO HOLDS", "A VALUE");
            say("Macro %d holds a value. Take its mappings off first", t->map[i].src + 1);
            return;
        }
    if (!cmd(FC_MACRO, C.trk, -1, 0, 1, n, 0))
        return;
    if (C.map_src[ML_MAC] >= n)
        C.map_src[ML_MAC] = 0;
    C.page[C.trk][DV_MACS] = clampi(C.page[C.trk][DV_MACS], 0, (n - 1) / 8);
    say("Count: %d macros", n);
}
static void mac_enter(void)
{
    if (T()->type == TY_EMPTY) {
        toast("EMPTY TRACK", "NO MACROS");
        say("An empty track has no macros");
        return;
    }
    C.dev[C.trk] = DV_MACS, C.indev[C.trk] = 0, C.page[C.trk][DV_MACS] = 0;     /* their place on the belt */
    C.mapv = 0, C.belt_until = 0, C.trig_view = C.pads_view = C.tset = 0;
    say_view();
}

/* ------------------------------------------------------------------ the host's own settings (docs/M0-AUDIT.md 99) */
const uint8_t FD_PROJ_RGB[16][3] = { { 40, 40, 40 }, { 255, 0, 0 }, { 255, 70, 0 }, { 255, 140, 0 }, { 255, 220, 0 }, { 140, 255, 0 }, { 0, 255, 0 }, { 0, 255, 120 },
                                     { 0, 255, 255 }, { 0, 140, 255 }, { 0, 0, 255 }, { 90, 0, 255 }, { 170, 0, 255 }, { 255, 0, 200 }, { 255, 60, 110 }, { 255, 255, 255 } };
const char *const FD_PROJ_COL[16] = { "NONE", "RED", "ORANGE", "AMBER", "YELLOW", "LIME", "GREEN", "MINT", "CYAN", "SKY", "BLUE", "INDIGO", "PURPLE", "PINK", "ROSE", "WHITE" };
static const char *const GRAB_NAME[4] = { "1 BAR", "2 BARS", "4 BARS", "8 BARS" }, *const METRO_NAME[3] = { "QUIET", "NORMAL", "LOUD" };
enum { ST_SPEECH, ST_SOUND, ST_METRO, ST_RECQ, ST_GRAB, ST_COUNT, ST_CLOCK, ST_FM1, ST_WHEEL, ST_PAGE, ST_REPORT, ST_ABOUT, ST_BETA, ST_EXIT, ST_N };
static int setup_do(int row) { return row >= ST_PAGE; }  /* a row a press does something on, not a choice: the page, SAVE REPORT, the version, EXIT */
static const char *const COUNT_NAME[3] = { "OFF", "1", "2" };
void fd_page_addr(const char *s) { snprintf(C.page_addr, sizeof C.page_addr, "%s", s ? s : ""); }
int c_more_pack(void) { return (C.set_grab & 3) | (C.set_recq & 1) << 2 | (C.set_metro & 3) << 3 | (C.set_count & 3) << 5 | (C.set_clock & 1) << 7 | 1 << 8 | (C.set_fm1 & 1) << 9 | (C.set_wheel & 1) << 10; }
void c_more_set(int v)
{
    if (v < 0 || !(v >> 8 & 1))
        v = 2 | 1 << 3 | 1 << 8;                        /* four bars, notes as played, the metronome as it was */
    C.set_grab = v & 3, C.set_recq = v >> 2 & 1, C.set_metro = (v >> 3 & 3) % 3, C.set_count = (v >> 5 & 3) % 3, C.set_clock = v >> 7 & 1, C.set_fm1 = v >> 9 & 1, C.set_wheel = v >> 10 & 1;
    q_rec_quant(C.set_recq), d_click_level(C.set_metro), q_count_in(C.set_count), q_clock_out(C.set_clock), fd_host_fm1 = C.set_fm1;
}
static int setup_read(int row) { return row == ST_ABOUT || row == ST_BETA || (row == ST_SOUND && !fd_sound_held()); }     /* only a reading (SOUND while nothing keeps the Move quiet: a press then lets nothing go) */
static int setup_n(int row) { return row == ST_SPEECH || row == ST_METRO || row == ST_COUNT ? 3 : row == ST_SOUND || row == ST_RECQ || row == ST_CLOCK || row == ST_FM1 || row == ST_WHEEL ? 2 : row == ST_GRAB ? 4 : 0; }
static int setup_get(int row) { return row == ST_SPEECH ? P.speech % 3 : row == ST_SOUND ? fd_sound_held() != 0 : row == ST_METRO ? C.set_metro : row == ST_RECQ ? C.set_recq : row == ST_GRAB ? C.set_grab : row == ST_COUNT ? C.set_count : row == ST_CLOCK ? C.set_clock : row == ST_FM1 ? C.set_fm1 : row == ST_WHEEL ? C.set_wheel : 0; }
static void setup_say2(int row, int changed);
static void setup_say(int row) { setup_say2(row, 0); }
/* changed: the value was just turned. Only the Speech setting's own change is said with speech off (core/say.c '!'):
 * landing on its row is not, or opening Shift + step 2 spoke with speech off (the owner, 7 December 2026) */
static void setup_say2(int row, int changed)
{
    if (row == ST_SPEECH) say(changed ? "!Speech %s" : "Speech %s", P.speech == SP_OFF ? "off" : P.speech == SP_ON ? "on" : "jog wheel");
    else if (row == ST_METRO) say("Metronome level: %s", C.set_metro == 0 ? "quiet" : C.set_metro == 2 ? "loud" : "normal");
    else if (row == ST_RECQ) say(C.set_recq ? "Record quantize: on. Notes recorded go on their steps exactly" : "Record quantize: off. Notes recorded stay where they were played");
    else if (row == ST_GRAB) say("Grab takes the last %s", C.set_grab == 0 ? "bar" : C.set_grab == 1 ? "2 bars" : C.set_grab == 2 ? "4 bars" : "8 bars");
    else if (row == ST_COUNT) say(C.set_count ? "Count in: %d bar%s. With Record on, Play is counted in" : "Count in: off", C.set_count, C.set_count == 1 ? "" : "s");
    else if (row == ST_CLOCK) say(C.set_clock ? "Clock out: on. The clock is sent as MIDI" : "Clock out: off");
    else if (row == ST_WHEEL) say(C.set_wheel ? "Wheel: all devices. Inside a device, the wheel goes on to the next device's pages" : "Wheel: one device");
    else if (row == ST_FM1) say(C.set_fm1 ? "FM-1: on. Fever Dream looks for an FM-1 on Wi-Fi to play it from" : "FM-1: off");
    else if (row == ST_PAGE) say(C.page_addr[0] ? "Page: the page in a browser is at %s, while the Move is on Wi-Fi" : "Page: this one serves no page", C.page_addr);
    else if (row == ST_REPORT) say("Save report: one file of this project and the log, to attach to a report of a fault. Press to save it");
    else if (row == ST_ABOUT) {                         /* the version, and the commit a letter at a time, as it is read out to someone */
        char sp[40] = "";
        const char *c = fd_commit();
        int i, k = 0;
        for (i = 0; c[i] && k < (int)sizeof sp - 3; i++)
            sp[k++] = c[i] == '+' ? '-' : c[i], sp[k++] = ' ';
        sp[k ? k - 1 : 0] = 0;
        say(strcmp(c, "unknown") ? "Version %s, built from commit %s%s" : "Version %s%s%s", fd_version(), strcmp(c, "unknown") ? sp : "", strchr(c, '+') ? ", with changes not committed" : "");
    } else if (row == ST_SOUND) {                       /* what keeps the Move's own sound quiet, if anything; a press lets it go */
        const int h = fd_sound_held();
        if (h == 1) say("Sound out: the test mode keeps it at %d percent. Press to turn the test mode off", fd_host_test_vol ? fd_host_test_vol() : 0);
        else say(h == 2 ? "Sound out: browser" : "Sound out: Move");
    } else if (row == ST_BETA) {                        /* which beta: "4", or "4+" for changes made after beta 4 */
        const char *b = fd_beta();
        if (!b[0]) say("Beta: none. This build is from before the first beta");
        else say("Beta %.*s%s", (int)strcspn(b, "+"), b, strchr(b, '+') ? ", with changes made after it" : "");
    } else say("EXIT TO MOVE");
}
static void setup_put(int row, int v)
{
    if (!setup_n(row) || v == setup_get(row))
        return;
    if (row == ST_SOUND) {                              /* to the Move: at once, and until LISTEN is clicked in a page. To a browser: only that click does it (docs/M0-AUDIT.md 213) */
        if (!v) {
            if (fd_sound_held() == 2)                   /* the page stops playing too: one click on LISTEN brings it back (docs/M0-AUDIT.md 215) */
                fd_listen_drop();
            fd_sound_free();
        }
        setup_say(ST_SOUND);
        return;
    }
    if (row == ST_SPEECH) cmd(FC_SPEECH, -1, -1, v, 0, 0, 0);
    else if (row == ST_METRO) C.set_metro = v, cmd(FC_HOST_SET, -1, -1, 1, v, 0, 0);
    else if (row == ST_RECQ) C.set_recq = v, cmd(FC_HOST_SET, -1, -1, 0, v, 0, 0);
    else if (row == ST_COUNT) C.set_count = v, cmd(FC_HOST_SET, -1, -1, 2, v, 0, 0);
    else if (row == ST_CLOCK) C.set_clock = v, cmd(FC_HOST_SET, -1, -1, 3, v, 0, 0);
    else if (row == ST_FM1) C.set_fm1 = v, cmd(FC_HOST_SET, -1, -1, 4, v, 0, 0);
    else if (row == ST_WHEEL) C.set_wheel = v, cmd(FC_HOST_SET, -1, -1, 5, v, 0, 0);
    else C.set_grab = v;
    setup_say2(row, 1);
}
void c_report_done(int ok, const char *name)
{
    if (ok) {
        toast("REPORT SAVED", "IN REPORTS");
        say("Report saved, as %s, in the reports folder beside the projects. The page opened from the Move hands it over: the Feverdream menu, the Move's newest report", name);
    } else {
        toast("SAVE REPORT", "NOT SAVED");
        say("The report could not be saved");
    }
}
/* The track's own list (a press of the wheel on its settings, docs/M0-AUDIT.md 99): what can be done with the track whole */
enum { TR_NAME, TR_COPY, TR_WIPE, TR_REMOVE, TR_ADD, TR_PRESETS, TR_LOADR, TR_SAVER, TR_SAVEFX, TR_N };
static const char *const TR_ROW[TR_N] = { "NAME", "COPY TO", "CLEAR", "REMOVE", "ADD", "PRESETS", "LOAD RACK", "SAVE RACK", "SAVE FX RACK" };
/* how many audio effects track or strip t has: an effects rack is saved only of one that has some (281) */
static int fx_count(int t)
{
    int i, n = 0;
    if (t >= FD_NT)
        return m_sx_n(&P, (t - FD_NT) % 3);
    for (i = 0; i < FD_NINS; i++)
        n += P.t[t].ins[i] != IN_NONE;
    return n;
}
static int trkto_at(int row) { return row < C.trk ? row : row + 1; }        /* the list of the other tracks: the track a row is */
/* The places of a track's sound or notes, a row each, each on or off (docs/M0-AUDIT.md 137): the knob on ROUTES picks
 * one place; this list, a wheel press there, adds and takes away one at a time */
static int rt_on(int row)
{
    const fd_track *k = T();
    const int u = C.rt_row[row % (FD_NT + 1)];
    if (C.rt_notes)
        return u && (k->evs >> (u - 1) & 1);
    return u ? (k->outs >> (u - 1) & 1) : !k->nomst || !(k->outs & ~(1u << C.trk));
}
#define NM_MACRO 101                                    /* .. and the kit's macro turned last (docs/M0-AUDIT.md 100) */
#define NM_TRACK 100                                    /* what a name being written is for, beside the PROJ_*: the chosen track */

/* ------------------------------------------------------------------ overlays: lists the wheel walks */
static const char *const SPEECH_NAME[3] = { "OFF", "ON", "JOG" };
static const char *const SEQ_NAME[SQ_N] = { "STEP", "LANES", "TUMBLE", "" };
/* the i-th of the sequencers a track can have: a kit's are STEP, LANES, TUMBLE; any other's STEP and TUMBLE */
static int seq_at(int i) { return T()->type == TY_KIT ? (i < 0 ? 0 : i > 2 ? 2 : i) : i > 0 ? SQ_TUMBLE : SQ_STEP; }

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
static void proj_show(const char *folder, char *out, int cap)
{
    int i;
    snprintf(out, (size_t)cap, "%s", folder);
    for (i = 0; out[i]; i++)
        out[i] = out[i] == '_' ? ' ' : out[i] >= 'a' && out[i] <= 'z' ? (char)(out[i] - 32) : out[i];
}
/* A device's sheet (6.8), as far as it is built: what can be kept of the device under the wheel, and brought back */
enum { SH_SRC, SH_LOADP, SH_SAVEP, SH_LOADK, SH_SAVEK, SH_LOADC, SH_SAVEC, SH_SAVEF, SH_MACROS, SH_RND, SH_EXP, SH_MAC, SH_COPY, SH_PASTE, SH_ZADD, SH_ZDEL, SH_N };
/* (the sheet's own words, 6.8: Load, Save As. Each fits the list's line at its full size) */
static const char *const SH_NAME[SH_N] = { "PAD SOUND", "LOAD", "SAVE AS", "LOAD KIT", "SAVE KIT", "LOAD RACK", "SAVE RACK", "SAVE FX RACK", "MACROS", "RANDOM", "HAND MAP", "MACRO MAP", "COPY", "PASTE", "ADD SOUND", "REMOVE ZONE" };
/* Tools (Shift + Step 13, docs/M0-AUDIT.md 89): what has no button and is no edit of a clip, for the chosen pad or sound */
enum { PT_BAKE, PT_BAKENEW, PT_TRIM, PT_NORM, PT_N };
static const char *const PT_NAME[PT_N] = { "BAKE", "BAKE NEW", "TRIM", "NORMALIZE" };
static const char *const PF_CURVE[3] = { "SOFT", "LINEAR", "HARD" }, *const PF_SENS[3] = { "LOW", "MEDIUM", "HIGH" };
int c_padfn_pack(void) { return (C.pf_fixed & 1) | (C.pf_level & 127) << 1 | (C.pf_curve & 3) << 8 | (C.pf_sens & 3) << 10; }
void c_padfn_set(int v)
{
    C.pf_fixed = v & 1, C.pf_level = (v >> 1 & 127) ? (v >> 1 & 127) : 100, C.pf_curve = (v >> 8 & 3) % 3, C.pf_sens = (v >> 10 & 3) % 3;
}
/* a pad struck that hard, as the settings make it */
static int pf_vel(int v)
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
static void padfn_say(int row)
{
    if (row == 0) say(C.pf_fixed ? "Velocity: fixed, at %d" : "Velocity: as played", C.pf_level);
    else if (row == 1) say("Fixed velocity: %d", C.pf_level);
    else if (row == 2) say("Velocity curve: %s", C.pf_curve == 0 ? "soft" : C.pf_curve == 2 ? "hard" : "linear");
    else say("Pad sensitivity: %s", C.pf_sens == 0 ? "low" : C.pf_sens == 2 ? "high" : "medium");
}
static int g_baking;                                    /* a bake asked for here is under way: one more than its pad */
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
enum { MO_REPLACE, MO_POWER, MO_REMOVE, MO_LOADP, MO_SAVEP, MO_COPY, MO_PASTE, MO_MACMAP, MO_RND, MO_EXP, MO_MACROS, MO_CLEAR };     /* (RANDOM, HAND MAP, MACROS: the track's, from any device on it: docs/DEVICES-PLAN.md 9.2) */
/* a modulator's own list (Shift and a press of the wheel on it, docs/DEVICES-PLAN.md 1.2.2) */
enum { MD_MAP, MD_MAPS, MD_REPLACE, MD_POWER, MD_REMOVE, MD_COPY, MD_PASTE, MD_N };
static const char *mod_name(int slot)                   /* "LFO 1": a modulator by its kind and its slot */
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
static const fd_map *mm_at(int row)                     /* MAPPINGS' row: its mapping as it is now; 0 if there is none there now */
{
    return row >= 0 && row < mm_build() ? &T()->map[C.mm_row[row]] : 0;
}
/* a mapping's value by its device and its name: "FILTER CUTOFF"; sp: for the voice */
static void map_where(int t, const fd_map *m, char *out, int cap, char *sp, int scap)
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
static int pt_get(int id) { return (int)lroundf(T()->synth[id]); }
static int pt_plugged(int k) { return pt_get(QT_C0 + 3 * k) > 0 && pt_get(QT_C0 + 3 * k + 1) > 0; }
static int pt_depth(int k) { return (int)lroundf((T()->synth[QT_C0 + 3 * k + 2] * 2 - 1) * 100); }
static void pt_stage(int st, int sel)
{
    C.ov_edit = st;
    C.ov_n = st == 0 ? QT_NCABLE : st == 1 ? QO_N : QI_N - 1;
    C.ov_sel = clampi(sel, 0, C.ov_n - 1);
    C.br.moved = C.now, C.br.dir = 0;
}
static void pt_say_cable(int k)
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
    switch (C.ov) {
    case OV_SETUP:
        if (i == ST_SPEECH) snprintf(out, (size_t)cap, "SPEECH %s", SPEECH_NAME[P.speech % 3]);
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
    case OV_MACRO:
        if (i == 0) snprintf(out, (size_t)cap, "NAME");
        else snprintf(out, (size_t)cap, "COUNT %d", T()->nmac);
        break;
    case OV_TRACK: snprintf(out, (size_t)cap, "%s", TR_ROW[C.trow[i & 7] % TR_N]); break;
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
    if (C.ov == OV_SETUP && !setup_do(i)) {
        static const char *const L[9] = { "SPEECH", "SOUND OUT", "METRO", "REC QUANT", "GRAB", "COUNT IN", "CLOCK OUT", "FM-1", "WHEEL" };
        snprintf(lab, (size_t)lcap, "%s", L[i < 9 ? i : 0]);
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
    else if (C.ov == OV_SETUP && !setup_do(C.ov_sel))
        has = 1, x = (float)setup_get(C.ov_sel) / (float)(setup_n(C.ov_sel) - 1);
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
    return lay == LY_STRUM ? "Six strings along the bottom, Mute All and Strum All at its ends. Above, chords on the scale: triad, seventh, sus. Last column: open, capo down, up"
         : lay == LY_CHROM ? "Isomorphic, every semitone: a pad a semitone, a row a fourth"
         : lay == LY_KEYS ? "Two keyboards, one over the other: white keys with the black keys above them"
         : lay == LY_OCT4 ? "Four octaves in key: a row an octave of the scale"
         : "Isomorphic, in key: only the notes of the scale";
}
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
    case OV_TRACK: return C.trow[row & 7] == TR_WIPE || C.trow[row & 7] == TR_REMOVE ? CUR_DO : CUR_OPEN;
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
    case OV_SHEET: return C.sheet[row % 16] == SH_ZADD ? CUR_OPEN : C.sheet[row % 16] == SH_SAVEP || C.sheet[row % 16] == SH_SAVEK || C.sheet[row % 16] == SH_SAVEC || C.sheet[row % 16] == SH_SAVEF || C.sheet[row % 16] >= SH_COPY ? CUR_DO : CUR_OPEN;
    case OV_LAYOUT: return c_lay_at(row) == C.lay_was ? CUR_USE : CUR_DO;
    case OV_ENGINE: return C.fx_kind[row % 48] == t->engine ? CUR_USE : CUR_DO;
    case OV_ADDI: return CUR_DO;
    case OV_PADFN: return row == 1 ? CUR_VALUE : CUR_CHOICE;
    case OV_ROUTE: return CUR_CHOICE;
    default: return CUR_DO;
    }
}
static void ov_say(void)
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
        say("%s. %s", b, lay_words(C.trk, c_lay_at(C.ov_sel)));
    else if (C.ov == OV_PADFN)
        padfn_say(C.ov_sel);
    else if (C.ov == OV_SETUP)
        setup_say(C.ov_sel);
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
    else if (C.ov == OV_TRACK && C.trow[C.ov_sel & 7] == TR_WIPE)
        say("Clear: every clip of the track emptied");
    else if (C.ov == OV_TRACK && C.trow[C.ov_sel & 7] == TR_REMOVE)
        say("Remove: the track left empty, with no instrument, effects or clips");
    else if (C.ov == OV_TRACK && C.trow_sx && C.trow[C.ov_sel & 7] == TR_LOADR)
        say("Load rack: one of your effects racks in place of %s's effects, macros and modulators", sx_name((C.trow_sx - 1) % 3));
    else if (C.ov == OV_TRACK && C.trow_sx && C.trow[C.ov_sel & 7] == TR_SAVER)
        say("Save rack: %s's effects with its macros and modulators, kept as an effects rack of yours", sx_name((C.trow_sx - 1) % 3));
    else if (C.ov == OV_TRACK && C.trow[C.ov_sel & 7] == TR_LOADR)
        say("Load rack: one of your racks in place of the whole track, its instrument or kit with its effects, MIDI effects, modulators and macros; or an effects rack in place of its effects");
    else if (C.ov == OV_TRACK && C.trow[C.ov_sel & 7] == TR_SAVER)
        say("Save rack: the whole track, its instrument or kit with its effects, MIDI effects, modulators and macros, kept as a rack of yours");
    else if (C.ov == OV_TRACK && C.trow[C.ov_sel & 7] == TR_SAVEFX)
        say("Save effects rack: this track's audio effects with its macros and modulators, kept as an effects rack of yours");
    else if (C.ov == OV_SHEET && C.sheet[C.ov_sel % 16] == SH_SAVEF)
        say("Save effects rack: this track's audio effects with its macros and modulators, kept as an effects rack of yours");
    else if (C.ov == OV_LIB && C.lib_fxat >= 0 && C.ov_sel >= C.lib_fxat)
        say("%s, an effects rack", C.browse[C.ov_sel % NBROWSE]);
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
            for (i = 0; i < FD_NBUILTIN && n < NBROWSE; i++)
                snprintf(C.browse[n], 160, "%s", FD_BUILTIN_NAME[i]), C.br.kind[n++] = BR_SOUND;
        else
            n += so_lib_dir2(C.br.place - 1, C.br.rel, C.browse + n, C.br.kind + n, NBROWSE - n, C.br.multi);
    }
    C.nbrowse = C.ov_n = n;
    C.ov_sel = clampi(C.ov_sel, 0, n - 1);
    C.br.loaded = -1, C.br.land = 0, C.br.moved = C.now, C.br.dir = 0;
}
/* what a row's sound is called by the project: a starter sound, or a file's path on this host. 0: none */
static int br_path(int row, char *out, int cap)
{
    char rel[600];
    if (row < 0 || row >= C.ov_n || C.br.kind[row] != BR_SOUND)
        return 0;
    if (C.br.place == 0)
        return snprintf(out, (size_t)cap, "builtin:%d", row - 1) > 0;
    snprintf(rel, sizeof rel, "%s%s%s", C.br.rel, C.br.rel[0] ? "/" : "", C.browse[row]);
    return so_lib_path(C.br.place - 1, rel, out, cap);
}
static void br_say(void)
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
static void zone_remove(void)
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
static void br_open(void)
{
    const fd_track *t = T();
    C.br.t = C.trk, C.br.slot = t->type == TY_KIT ? m_cur_slot(t) : t->type == TY_SAMPLER ? 0 : t->type == TY_SYNTH && t->engine == EN_ELASTI ? el_place(t->synth) : -1;      /* (a kit: the chosen pad's chosen layer; an ELASTICAT: the one of its sixteen its SAMPLE value names, docs/M0-AUDIT.md 110) */
    C.br.multi = t->type == TY_SYNTH && t->engine == EN_MULTI;
    C.br.zones = is_zones(C.trk);                       /* ZONES: a press adds the sound as a new zone; nothing is loaded while the wheel walks */
    if (C.br.multi)
        C.br.slot = 0, C.br.place = -1, C.br.rel[0] = 0;
    else if (C.br.place == 4 || (C.br.zones && C.br.place == 0))     /* it was last among MULTI's instruments, or ZONES among the starter sounds it cannot hold: from the top */
        C.br.place = -1, C.br.rel[0] = 0;
    C.br.changed = 0, C.br.strike = 0, C.br.had = C.br.slot >= 0 && u_place_newest(C.br.t, C.br.slot);    /* (a step of that place's already: the browsing goes on with it, and Back reloads what it held) */
    snprintf(C.br.was, sizeof C.br.was, "%s", C.br.slot >= 0 ? t->slot[C.br.slot].path : C.br.zones && t->nzone ? t->slot[t->zsel & (FD_NSLOT - 1)].path : "");
    br_seek(C.br.slot >= 0 || (C.br.zones && C.br.was[0] && strncmp(C.br.was, "builtin:", 8)) ? C.br.was : 0);     /* (ZONES: where the chosen zone's sound lies) */
}
/* the row's sound onto the pad; heard once, if the clock is stopped */
static int br_load(int row)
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
static void br_enter(int row)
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
static int br_up(void)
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
static void br_back(void)
{
    if (br_up())
        return;
    C.ov = OV_NONE;
    if (C.br.changed && C.br.slot >= 0) {
        if (!C.br.had && u_place_newest(C.br.t, C.br.slot))     /* the step the browsing made: undone, the place has what it held (docs/M0-AUDIT.md 132) */
            cmdq(FC_UNDO, -1, -1, -1, 0, 0, 0, 0, 0, 0);
        else if (C.br.was[0])
            cmdq(FC_PAD_FILE, C.br.t, -1, -1, C.br.slot, 0, 0, 0, C.br.was, (int)strlen(C.br.was));
        else if (P.t[C.br.t].type == TY_KIT)
            cmd(FC_PAD_CLEAR, C.br.t, -1, C.br.slot, 0, 0, 0);
        C.br.changed = 0;
    }
    say_view();
}
/* the wheel moved the list: where it rests is loaded a moment later */
static void br_moved(int d)
{
    C.br.moved = C.now, C.br.dir = d > 0 ? 1 : -1;
    C.br.land = C.br.kind[C.ov_sel] == BR_SOUND && C.br.slot >= 0 && C.ov_sel != C.br.loaded && !C.br.multi ? C.now : 0;      /* (an instrument is read only when it is asked for: it can be very large) */
    C.br.strike = 0;
}
/* another pad of the kit pressed while browsing: the browser is that pad's now, and what the first took is kept */
static void br_target(int slot)
{
    if (slot == C.br.slot || C.br.t != C.trk)
        return;
    C.br.slot = slot, C.br.changed = 0, C.br.strike = 0, C.br.had = u_place_newest(C.br.t, slot);
    snprintf(C.br.was, sizeof C.br.was, "%s", P.t[C.br.t].slot[slot].path);
    br_seek(C.br.was);
}
static void br_tick(void)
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
            C.br.note_t = C.br.t, C.br.note_p = P.t[C.br.t].type == TY_KIT ? 36 + C.br.slot : 60;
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
static void sx_target_sweep(void)
{
    if (C.ov == OV_NONE)
        C.fx_sx = C.mod_sx = 0, C.trow_sx = 0;
}
static void trk_lists(void) { C.fx_sx = C.mod_sx = 0, C.trow_sx = 0; }     /* a track's own list about to open: the track's */
static void rec_end(void);
/* What a change of side leaves behind: the mode's quick click and Shift + Note (the tracks, or the returns and the
 * master) both end Sampling Mode, put a layout being tried back, close any list, let go of held steps and Loop, and
 * drop a return's list target (C8, 284) */
static void view_reset(void)
{
    if (C.sampling) {                                   /* out of Sampling Mode first, its recording ended and kept */
        if (c_rec_busy())
            rec_end();
        C.sampling = 0, C.rec_pad = -1;
    }
    if (C.ov == OV_LAYOUT)
        param(C.trk, DV_PADS, PD_LAYOUT, (float)C.lay_was, -1);
    C.ov = OV_NONE, C.trig_view = 0, C.pads_view = 0, C.tset = 0, C.loop_latch = 0, C.mapv = C.grab = 0;
    memset(C.step, 0, sizeof C.step);
    C.loop.down = 0;                                    /* (Loop held across the change is neither side's click) */
    trk_lists();
}
static void ov_open(int ov)
{
    C.ov = ov, C.ov_sel = 0, C.ov_step = -1, C.ov_edit = 0, C.ov_open_t = C.now;
    if (ov != OV_FXOPT && ov != OV_FX && ov != OV_LIB)  /* (a strip's effect's options list, and the lists it opens, are the strip's; any other list is a track's: 264) */
        C.fx_sx = 0;
    C.br.moved = C.now, C.br.dir = 0;                   /* (every list is drawn as the sound browser is, and slides as it does) */
    switch (ov) {
    case OV_SETUP: C.ov_n = ST_N; break;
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
        static const uint8_t KIT[4] = { LK_PITCH, LK_VEL, LK_LAYERS, LK_BOTH }, KEYS[5] = { LY_INKEY, LY_CHROM, LY_KEYS, LY_OCT4, LY_STRUM };
        const int kit = T()->type == TY_KIT, strum = T()->type == TY_SYNTH && T()->engine == EN_STRUM;
        int i;
        C.ov_n = strum ? 5 : 4, C.lay_was = kit ? (T()->layout < LK_N ? T()->layout : LK_VEL) : T()->layout % LY_N;    /* (STRUM's own layout, for STRUM alone) */
        for (i = 0; i < C.ov_n; i++) {
            C.lay_row[i] = kit ? KIT[i] : KEYS[i];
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
        for (C.ov_n = 0, k = MZ_NONE + 1; k < MZ_N; k++) {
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
        say("%s", C.br.multi ? "Instruments" : T()->type == TY_KIT ? "Sounds for the pad" : T()->type == TY_AUDIO ? "Sounds for the clip" : "Sounds");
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

/* ------------------------------------------------------------------ the sequencers, and the tools (7.6, 11) */
static int tools_sound(void) { return c_lo() < FD_NT && T()->type == TY_AUDIO; }     /* the lane owner's clip is of sound: the belt holds SLICE TO KIT alone (a return's never: 278) */
const char *const TOOL_NAME[TOOL_N] = { "EUCLID", "ROTATE", "SHIFT", "REVERSE", "INVERT", "DENSITY", "QUANTIZE", "SLICE TO KIT" };
/* (SLICE TO KIT's amount is the count as a power of two: 1 to 5 are 2 to 32 slices) */
static const int8_t TOOL_LO[TOOL_N] = { 1, -15, -15, 0, 0, 0, 0, 1 }, TOOL_HI[TOOL_N] = { 16, 15, 15, 0, 0, 100, 0, 5 }, TOOL_DEF[TOOL_N] = { 4, 1, 1, 0, 0, 50, 0, 3 };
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
    const fd_clip *cl = &T()->clip[T()->clip_sel];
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
static void slice_to_kit(int n, int to)
{
    const int t = C.trk, c = T()->clip_sel, was = P.t[to].type;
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
static void tool_apply(int tool)
{
    const int t = C.trk, sx = c_lo() >= FD_NT, kit = !sx && T()->type == TY_KIT, row = tool == TOOL_EUCLID || tool == TOOL_INVERT;
    const int pitch = sx ? (row || tool == TOOL_DENSITY ? 60 : -1) : kit ? kit_pitch() : row ? (C.nlast[t] ? C.last[t][0] : -1) : -1, amt = tool_amount(tool);     /* (a return's steps: one row, the pitch its SEQ's tools give it, 278) */
    char what[24], nm[8] = "";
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
        m_note_name(pitch, nm);
    toast(what, "DONE");
    say("%s, done%s%s", what, nm[0] ? ", on " : kit ? ", on the chosen pad" : "", nm);
}

/* a device of the chain switched off, or on again: Mute and a press of the wheel, or the effect's own list */
static void device_power(int dv)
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
static void mod_remove(int slot)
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
static void fx_remove(int slot)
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
static void mfx_remove(int slot)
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
static int fxo_kind(void) { return C.fx_sx ? m_sx_kind(&P, C.fx_sx - 1, C.fx_at & (FD_NINS - 1)) : P.t[C.trk].ins[C.fx_at & (FD_NINS - 1)]; }     /* the effect the options list is on: a track's or a strip's (264) */
static const int16_t *fxo_blob(void) { return C.fx_sx ? P.xblob[C.fx_sx - 1][C.fx_at & (FD_NINS - 1)] : P.t[C.trk].iblob[C.fx_at & (FD_NINS - 1)]; }
static int fx_eq8(void) { return fxo_kind() == IN_EQ8; }
static int fxopt_n(void) { return 9 + (fx_eq8() ? 5 : 0); }     /* an effect's list, before its COPY and PASTE: MACRO MAP on every track (docs/DEVICES-PLAN.md 7.4), and the track's MACROS (9.2); EQ 8's switches */
static void e8sw_text(int row, char *out, int cap)
{
    static const char *const NM[5] = { "MODE", "EDIT", "ADAPT Q", "OVERSAMPLE", "SPECTRUM" };
    const int16_t *B = fxo_blob();
    const int k = row - 9, v = B[E8SW_AT[k]], mode = B[E8_MODE];
    const char *w = k == 0 ? (v == 2 ? "M/S" : v == 1 ? "L/R" : "STEREO") : k == 1 ? (mode == 0 ? "-" : mode == 1 ? (v ? "RIGHT" : "LEFT") : (v ? "SIDE" : "MID"))
                  : k == 4 ? (v == 2 ? "POST" : v == 1 ? "PRE" : "OFF") : v ? "ON" : "OFF";
    snprintf(out, (size_t)cap, "%s: %s", NM[k], w);
}
static void e8sw_step(int row, int n)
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
static void dev_copy(int place)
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
static void sx_dev_copy(int s, int pl)                 /* a strip's effect onto the device clipboard, as a track's effect (264) */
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
static void sx_dev_paste(int s, int pl)                /* the device clipboard onto a strip's effect, as a track's PASTE row does (264) */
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
static void dev_paste(int place)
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
static void lib_open(int kit, int place)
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
static void lib_open_fx(int t)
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
static void lib_save_fx(int t)                          /* an effects rack of track or strip t (281), under a name made ready */
{
    C.lib_kit = 2, C.lib_place = -1;
    snprintf(C.lib_sub, sizeof C.lib_sub, "fx-chains");
    snprintf(C.lib_name, sizeof C.lib_name, "FX RACK");
    C.lib_ask = LIB_SAVE_KIT, C.lib_t = t;
}
static void lib_save(int kit, int place)                 /* under a name made ready, as Move makes one: what it is, and a number */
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
    static const char *const DONE[] = { "", "OPENED", "NEW", "COPY KEPT", "FORGOTTEN", "SAVED", "SAVED AS", "SAVED AS", "RENAMED" };
    char b[48];
    if (!ok) {
        toast("NOT DONE", "");
        say("%s", text && text[0] ? text : "That could not be done");
        return;
    }
    if (what == PROJ_OPEN || what == PROJ_NEW) {
        int t;
        C.sampling = 0, C.rec_seen = 0, C.rec_pad = -1, C.mixer = 0, C.mix_from = 0, C.trig_view = 0, C.pads_view = 0, C.loop_latch = 0, C.ov = OV_NONE;
        C.mapv = C.grab = C.tcb = 0;
        free(C.dcb), C.dcb = 0, C.dcb_kind = DC_NONE;   /* (a device copied names sounds the project it left stores) */
        C.tset = 0;                                     /* (nothing of the hand's on the project before stays: its settings page, where its pitches stood, its last notes) */
        memset(C.pbase, 0, sizeof C.pbase), memset(C.lastsemi, 0, sizeof C.lastsemi), memset(C.nlast, 0, sizeof C.nlast);
        C.cb_n = 0, C.cb_armed = 0, C.ccb_has = 0, C.pcb_has = 0, C.edit_open = 0;
        memset(C.cb_mark, 0, sizeof C.cb_mark), memset(C.step, 0, sizeof C.step), memset(C.spage, 0, sizeof C.spage);
        memset(C.page, 0, sizeof C.page), memset(C.indev, 0, sizeof C.indev);
        for (t = 0; t < FD_NT; t++)
            C.dev[t] = DV_SOUND;
        C.scene_top = 0;
        C.syn_on = 0, C.trk = 0, C.bank = 0;             /* (the project opened says what is chosen in it) */
    }
    proj_show(text, b, sizeof b);
    msg(DONE[what % 9], b);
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
static void name_say(void)
{
    const int n = (int)strlen(C.nm);
    if (C.nm_ok) say("Confirm: %s", C.nm[0] ? C.nm : "no letters");
    else if (C.nm_pos >= n) say("%s, end", C.nm[0] ? C.nm : "No letters");
    else if (C.nm[C.nm_pos] == ' ') say("Space, place %d", C.nm_pos + 1);
    else say("%c, place %d", C.nm[C.nm_pos], C.nm_pos + 1);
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
    } else
        C.nm[C.nm_pos] = ch;
    C.nm_ok = 0;
    return 1;
}
static void name_letter(int d)                          /* the mark's letter, d places on among the wheel's, and round */
{
    const int n = (int)strlen(C.nm), at = C.nm_pos < n ? c_name_at(C.nm[C.nm_pos]) + d : d > 0 ? d - 1 : NAME_NCH + d;
    const char ch = c_name_ch(at);
    if (!d || !name_put(ch))
        return;
    C.nm_strip = 1;
    if (ch == ' ') say("Space");
    else say("%c", ch);
}
static void name_type(char ch)                          /* a pad: its character at the mark, and the mark moves on */
{
    if (!name_put(ch))
        return;
    C.nm_pos++, C.nm_edit = 0, C.nm_strip = 0;
    say("%s", C.nm);
}
static void name_delete(void)                           /* Delete: the letter before the mark goes; at the name's start, the one on it */
{
    const int n = (int)strlen(C.nm), at = C.nm_pos > 0 ? C.nm_pos - 1 : 0;
    if (!n)
        return;
    memmove(C.nm + at, C.nm + at + 1, strlen(C.nm + at));
    C.nm_pos = (uint8_t)at, C.nm_ok = 0;
    say("%s", C.nm[0] ? C.nm : "No letters");
}
/* Names made up, knob 8: to the right a new one, to the left back through the ones made, the name come in with the
 * first. Two short words of a list each, which is this build's own stand-in until it follows the owner's generator */
static void name_made(int d)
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
static void name_done(void)                             /* the tick, or Capture: the name kept, with no spaces at its end */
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
static void name_side(int d)                            /* Left and Right: between the name and the tick */
{
    C.nm_ok = d > 0, C.nm_edit = 0, C.nm_strip = 0;
    name_say();
}

static void rt_set(int row, int on)                     /* a place in the list of ROUTES made or taken away, and said */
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
static void pl_close(void)                              /* pinned: a second click of the wheel, Back or Capture. Each press has gone there already */
{
    C.ov = OV_NONE, C.pl_pin = 0;
    say_view();
}
static void mx_go(void);
static void sv_go(void);
static void press(btn *b);
static void sv_pad(int pad);
static void sv_turn(int d);
static void pl_go(void)                                 /* there; and where the mark was never moved, nothing has changed */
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
static void pl_pad(int pad)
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
static void pl_turn(int d)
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
static const char *sx_name(int s);
static void sx_page_say(int s);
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
static void pl_tick(void)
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

static void ov_press(void)
{
    const fd_track *t = T();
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
            if (cmd(FC_SAMPLE_EDIT, C.trk, t->clip_sel, 0, what == PT_NORM, 0, 0)) {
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
        } else if (C.ov_sel == ST_BETA)
            setup_say(ST_BETA);
        else if (C.ov_sel == ST_SOUND)                  /* the Move's own sound back; with nothing keeping it quiet, only said */
            setup_read(ST_SOUND) ? setup_say(ST_SOUND) : setup_put(ST_SOUND, 0);
        else if (C.ov_sel != ST_EXIT)
            setup_put(C.ov_sel, (setup_get(C.ov_sel) + 1) % setup_n(C.ov_sel));
        else
            C.leave = 1;
        return;
    case OV_TRACK: {
        const int what = C.trow[C.ov_sel & 7], tk = C.trk, step = C.ov_step;
        if (C.trow_sx) {                                /* a return's or the master's (281): its effects racks */
            const int st = FD_NT + (C.trow_sx - 1) % 3;
            C.ov = OV_NONE;
            if (what == TR_LOADR) lib_open_fx(st);
            else if (what == TR_SAVER) lib_save_fx(st);
            return;
        }
        char a[12];
        snprintf(a, sizeof a, "TRACK %d", tk + 1);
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
            for (i = 0; i < FD_NC; i++)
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
            keep("CLIP SOUND");
            if (clip(FC_AUDIO_CLIP, 0, place, 0, 0))
                msg("LOADED", b);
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

static void loop_show(void) { C.pop = POP_LOOP, C.pop_until = C.now + 1000u; }     /* the Loop screen, for a second after Loop is let go too; what changed is said by whoever changed it */
static void loop_pop(void)
{
    char b[20];
    loop_text(c_clip(), b, sizeof b);
    C.pop = POP_LOOP, C.pop_until = C.now + 1000u;
    snprintf(C.pop_num, sizeof C.pop_num, "%s", b);
    say("Loop: %s", b);
}

static void lane_put_k(int which, int v, int once);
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
    clip(FC_CLIP_SPAN, la, clampi(len, 1, (FD_NPAGE - la) * 16), -1, 0);
    lanes_follow();
    if (C.spage[t] < c->la || C.spage[t] > m_clip_end(c))
        C.spage[t] = c->la;
    C.ghost = 0;
    loop_pop();
}

static void loop_trim(void)                             /* Back held + Loop: the pages with steps on them */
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

static void page_show(int p)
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

static void loop_step_down(int i)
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

static void loop_step_up(int i)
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
static void lane_put_k(int which, int v, int once)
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
static void loop_pad(int pad)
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
        clip(FC_CLIP_SPAN, -1, (m_clip_end(c) - c->la) * 16 + k, -1, 0);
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
static void note_step_down(int i)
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
        step_fill(s, pp, pv, np);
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

static void note_step_up(int i)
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
            step_fill(s, SP, SV, 1);
            say("Step %d on", i + 1);
        } else {
            last_default();
            step_fill(s, C.last[t], C.lastv[t], C.nlast[t]);
            say("Step %d on", i + 1);
        }
    }
    b->down = b->held = b->used = 0;
}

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
static void back_click(void);
static void shift_step(int i)
{
    const fd_clip *c = c_clip();
    const int t = C.trk;
    int k;
    if (C.ov == OV_BROWSE)                              /* a sound is being chosen: that is ended with Back or a press first */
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
        {
            const float speed = c->speed;
            cmd(FC_LAUNCH, C.trk, k, 2, 0, 0, 0);       /* chosen, and playing from the next bar */
            cmdq(FC_PARAM_SET, C.trk, k, DV_SEQ, CL_SPEED, -1, 0, speed, 0, 0);     /* at the speed of the one it was made from: which makes it a clip */
        }
        C.spage[C.trk] = 0;
        {
            char a[12];
            snprintf(a, sizeof a, "CLIP %d", k + 1);
            msg("NEW", a);
        }
        return;
    case 14:
        if (c->la * 16 + 2 * c->len > FD_NS) {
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
static void track_select(int t)
{
    C.trk = clampi(t, 0, FD_NT - 1);
    C.bank = C.trk / 4;
    C.indev[C.trk] = 0;                                 /* back at the chain, the wheel on the device last entered */
    C.tpop_until = C.now + 1000u, C.tpop_trk = C.trk;   /* the track popup: number, type, preset */
    C.trig_view = 0, C.pads_view = 0, C.ghost = 0, C.ov = OV_NONE, C.mapv = C.grab = 0;
    if (C.spage[C.trk] >= c_clip()->pages)
        C.spage[C.trk] = c_clip()->la;
    say_view();
}

static void track_mute(int t, int solo)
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
static void pad_mute(int t, int slot, int solo)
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

static void level_pop(int t, int d)
{
    const fd_param *p = &dev_of(t, DV_MIX)->par[MX_LEVEL];
    char num[16], unit[8], sp[64], lab[16];
    param(t, DV_MIX, MX_LEVEL, clampf(P.t[t].level + (float)d * (c_shift() ? 0.0005f : 0.005f), 0, 1), -1);
    par_text(p, P.t[t].level, num, unit, sp);
    snprintf(lab, sizeof lab, "TRACK %d", t + 1);
    pop_text(lab, num, unit, P.t[t].level);
    say("Track %d level: %s decibels", t + 1, num);
}

static btn g_ms[16];                                    /* the steps as S1 and S2 (mix_step_*) */
static int held_sx(void)                                /* among the returns, a strip's button held: the strip, else -1 (263) */
{
    int i;
    for (i = 0; c_sview() && C.mode == MODE_NOTE && i < 3; i++)
        if (C.trkb[i].down)
            return i;
    return -1;
}
static int held_track(void)                             /* a track button held in Note Mode, or an odd step in Session */
{
    int i;
    if (c_sview() && C.mode == MODE_NOTE)               /* (the buttons are the returns' there: held_sx) */
        return -1;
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
static const char *sx_name(int s);

/* a track chosen from the mixer: as its button chooses it, with no popup and no words, and the mixer stays */
static void mix_choose(int t)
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
typedef struct { uint8_t down, began, dead, spg, press[4]; int into; uint32_t at[4], t, wait; } fader;       /* down: its pads held, a bit a pad from the bottom; at: when each went down; dead: refused, until let go; into: where its step of undo is: the clip its locks are recorded in, else the track (-1) */
static fader g_fad[FD_NT];
static uint32_t g_fad_n, g_fad_show[FD_NT];             /* presses so far, so that of two pads the later is known; until when a track's level stands */

/* the page the pad faders are for: TRACK's is the value its last touched knob turns (the owner, docs/M0-AUDIT.md 223) */
int c_fad_pg(void) { return C.spg == SP_TRACK ? SP_LEVEL + (C.tpar & 3) : C.spg; }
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
        cmdq(FC_LOCK_REC_END, -1, -1, -1, 0, 0, 0, 0, 0, 0);
}
static void fad_down(int pad)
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
static int fad_up(int pad)                              /* 1: it was held as a fader */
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
static void fad_tick(void)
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
static int c_cols_sx(void) { return c_mixbank() || c_ssview(); }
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
static void mix_step_down(int i)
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
static int mix_step_up(int i)                           /* 1: it was held as one of these */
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
static int lo_has(int lo, int c);
static int lo_clip(int lo);
static int lo_plays(int lo, int c);
/* the scene's lights ask what its button launches and stops (310): every lane owner, the returns' and the master's clips with the tracks'
 * (BETA-18-REVIEW-3 V3, docs/M0-AUDIT.md 331). Playing: a clip of the row plays and nothing of another row does; a head on an empty clip
 * plays nothing (324) */
int c_scene_playing(int scene)
{
    int lo, any = 0;
    if (!Q.playing)
        return 0;
    for (lo = 0; lo < FD_NT + 3; lo++) {
        if (lo_plays(lo, scene))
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

static int16_t g_sess_held[32];                         /* a session pad held on a clip it launched: one more than its track * 16 + clip; its release is the clip's (a GATE's stops it) */
static int lo_has(int lo, int c);
static void session_pad(int pad, int vel)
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
    if (C.copy.down) {
        if (lo_has(t, sc)) {
            C.ccb_has = 1, C.ccb_t = t, C.ccb_c = sc, cb_unarm();
            say("Clip copied");
        } else if (C.ccb_has && (C.ccb_t >= FD_NT) != sx) {     /* between a track and a return or the master: refused, in the page's words (275) */
            toast("NOT DONE", "");
            if (sx)
                say("A clip of a track holds notes: it is pasted onto a track. %s's clips hold locks only", who);
            else
                say("A clip of %s holds locks only: it is pasted onto a return or the master", sx_name((C.ccb_t - FD_NT) % 3));
        } else if (C.ccb_has) {
            keep("PASTE CLIP");
            if (clipx(FC_CLIP_COPY, C.ccb_t, C.ccb_c, t, sc, 0, 0) && R.result > 0)     /* locks whose kind of device this track has not (261) */
                say("Clip pasted, %d lock%s dropped", (int)R.result, R.result == 1 ? "" : "s");
            else if (!R.err[0])
                say("Clip pasted");
        }
        return;
    }
    if (C.del.down) {
        if (lo_has(t, sc)) {
            if (pl->clip == sc)
                cmd(FC_LAUNCH, t, -1, 3, 0, 0, 0);
            keep("DELETE CLIP");
            clipx(FC_CLIP_OP, t, sc, 0, 0, 0, 0);
            msg("CLIP", "DELETED");
        }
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
static void session_pad_up(int pad)
{
    if (pad < 0 || pad >= 32 || !g_sess_held[pad])
        return;
    cmd(FC_LAUNCH, (g_sess_held[pad] - 1) / 16, (g_sess_held[pad] - 1) % 16, 2 | 16, 0, 0, 0);
    g_sess_held[pad] = 0;
}

static void session_track_btn(int row)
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

/* ------------------------------------------------------------------ encoders, Volume, the wheel */
/* ------------------------------------------------------------------ Sampling Mode (10; docs/M0-AUDIT.md 43) */
/* A layer over an audio track (R3: it takes the pads, the steps and the knobs, and what has no job is dark and dead).
 * The left sixteen pads are the track's sixteen clips, the first at the top left as Session Mode has its scenes: a
 * press records into that clip, and any pad ends it; a pad held past the hold window ends it when let go (1.1). The
 * wheel chooses what is recorded. A press of it lets the input be heard through the track, or stops that. Sampling or
 * Back leaves, ending a recording under way and keeping it. Delete + a pad drops one, and nothing of it is kept.
 * The engine records into an audio track's clip and nowhere else, so that is all this mode does yet. */
/* what a recording is made from: the name for the screen, and the words (a track by its number and its name) */
const char *c_rec_name(int src)
{
    static const char *const N[RS_N] = { "INPUT", "LEFT", "RIGHT", "THE MIX" };
    static char b[12];
    if (src > RS_TRACK && src <= RS_LAST) {
        snprintf(b, sizeof b, "TRACK %d", src - RS_OF(0) + 1);
        return b;
    }
    return src == RS_TRACK ? "TRACK IN" : N[src >= 0 && src < RS_N ? src : 0];
}
const char *c_rec_say(int src)
{
    static const char *const N[RS_N] = { "the input", "the input's left side", "the input's right side", "the mix" };
    static char b[48];
    if (src > RS_TRACK && src <= RS_LAST) {
        snprintf(b, sizeof b, "track %d, %s", src - RS_OF(0) + 1, P.t[src - RS_OF(0)].name);
        return b;
    }
    return src == RS_TRACK ? "what comes into the track" : N[src >= 0 && src < RS_N ? src : 0];
}
int c_rec_busy(void) { const int st = rc_get()->state; return st == RC_WAIT || st == RC_ON || st == RC_END; }
int c_samp_clip(int pad) { return pad % 8 < 4 ? (3 - pad / 8) * 4 + pad % 8 : -1; }

static void rec_end(void)
{
    const fd_rec *q = rc_get();
    const int waiting = q->state == RC_WAIT;
    if (cmd(FC_AUDIO_REC, q->t, q->c, 0, 0, 0, 0))
        say(waiting ? "Not recording after all" : Q.playing && q->quant ? "The recording ends at the coming bar" : "The recording has ended");
}
static void sampling_leave(void)
{
    if (c_rec_busy())
        rec_end();
    C.sampling = 0, C.rec_pad = -1, C.howl_until = 0;
    say_view();
}
static void sampling_toggle(void)
{
    if (C.sampling) {
        sampling_leave();
        return;
    }
    if (T()->type != TY_AUDIO && T()->type != TY_KIT) {     /* (a kit records into its pads: docs/M0-AUDIT.md 98) */
        toast("AUDIO", "OR KIT ONLY");
        say("Sound is recorded into an audio track's clip or a kit's pad. Track %d is neither", C.trk + 1);
        return;
    }
    C.ov = OV_NONE, C.mixer = 0, C.mix_from = 0, C.trig_view = 0, C.pads_view = 0, C.loop_latch = 0, C.mode = MODE_NOTE;
    memset(C.step, 0, sizeof C.step);
    C.sampling = 1, C.rec_pad = -1, C.howl_until = 0;
    C.toast_until = 0, C.pop = POP_NONE;                /* (its screen is not hidden behind the last thing's message) */
    say_view();
}
/* An audio track that another track is sent to, or that takes its input from one, records that: what comes into it
 * (docs/M0-AUDIT.md 126). Any other records what the wheel chose here */
static int rec_track_in(int t)
{
    int u;
    if (P.t[t].type != TY_AUDIO)
        return 0;
    if (P.t[t].afrom >= AF_TRACK)
        return 1;
    for (u = 0; u < FD_NT; u++)
        if (u != t && P.t[u].outs >> t & 1)
            return 1;
    return 0;
}
/* app.c has begun the recording a pad asked for, or the engine refused it */
void c_rec_asked(int ok, const char *err)
{
    if (!ok) {
        C.rec_pad = -1;
        toast("NOT DONE", "");
        say("%s", err && err[0] ? err : "The recording could not be begun");
        return;
    }
    if (C.rec_slot >= 0) say("Recording %s into pad %d, %s", c_rec_say(C.rec_src), C.rec_slot + 1, c_pad_name(C.rec_t, C.rec_slot));
    else say(Q.playing ? "Recording %s into clip %d from the next bar" : "Recording %s into clip %d", rec_track_in(C.rec_t) ? "what comes into the track" : c_rec_say(C.rec_src), C.rec_c + 1);
}
static void sampling_pad(int pad)
{
    const int c = c_samp_clip(pad);
    const fd_rec *q = rc_get();
    if (C.del.down) {                                   /* Delete + a pad: the recording under way is dropped */
        if (c_rec_busy() && cmd(FC_AUDIO_REC, q->t, q->c, 2, 0, 0, 0)) {
            C.rec_seen = 0;
            msg("RECORDING", "DROPPED");
        }
        return;
    }
    if (c_rec_busy()) {                                 /* any pad ends it */
        rec_end();
        return;
    }
    if (T()->type == TY_KIT) {                          /* a kit: the pad pressed is the pad recorded into (docs/M0-AUDIT.md 98) */
        const int pitch = c_pad_pitch(C.trk, pad), kp = pitch - 36;
        if (pitch < 0 || kp < 0 || kp >= FD_NPAD || C.rec_ask)
            return;
        if (q->state != RC_IDLE) {
            toast("WAIT", "");
            say("The last recording is still being put away");
            return;
        }
        cmd(FC_PAD_SELECT, C.trk, -1, kp, 0, 0, 0);
        C.rec_ask = 1 + C.rec_src, C.rec_t = C.trk, C.rec_c = T()->clip_sel, C.rec_slot = kp, C.rec_pad = pad, C.rec_pad_t = C.now;
        return;
    }
    if (c < 0 || C.rec_ask)
        return;
    if (q->state != RC_IDLE) {
        toast("WAIT", "");
        say("The last recording is still being put away");
        return;
    }
    cmd(FC_LAUNCH, C.trk, c, 4, 0, 0, 0);               /* the clip is chosen, and nothing launched */
    C.rec_ask = 1 + (rec_track_in(C.trk) ? RS_TRACK : C.rec_src), C.rec_t = C.trk, C.rec_c = c, C.rec_slot = -1, C.rec_pad = pad, C.rec_pad_t = C.now;
}
static void sampling_pad_up(int pad)
{
    if (pad != C.rec_pad)
        return;
    C.rec_pad = -1;
    if (C.now - C.rec_pad_t >= FD_HOLD_MS && c_rec_busy())      /* held past the window: it ends when let go */
        rec_end();
}
static int rec_side(void) { return C.rec_src == RS_LEFT ? 1 : C.rec_src == RS_RIGHT ? 2 : 0; }
static void sampling_turn(int d)
{
    const int was = C.rec_src;
    if (c_rec_busy()) {
        say("A recording is under way: what it is made from stays");
        return;
    }
    {                                                   /* the input, its sides, the mix, then each track that holds something (docs/M0-AUDIT.md 127) */
        int v = was, n = d < 0 ? -d : d;
        while (n-- > 0) {
            int w = v;
            do
                w += d < 0 ? -1 : 1;
            while (w == RS_TRACK || (w > RS_TRACK && w <= RS_LAST && (w - RS_OF(0) == C.trk || P.t[w - RS_OF(0)].type == TY_EMPTY)));      /* (not itself, nor a track that holds nothing) */
            if (w < 0 || w > RS_LAST)
                break;
            v = w;
        }
        C.rec_src = v;
    }
    if (was == C.rec_src)
        return;
    C.howl_until = 0;
    if (T()->ain && C.rec_src < RS_MIX)                /* the track hears the input: it hears the side now chosen */
        cmd(FC_ROUTE, -1, -1, PT_AUDIO_IN, 4 * C.trk + PT_AU_IN, 1, (float)rec_side());
    say("Record from %s", c_rec_say(C.rec_src));
}
/* The input heard through the track. A speaker beside a microphone howls: where the Move's own speaker is playing and
 * a line is not known to be plugged in, the first press only warns, and a second within four seconds does it. It
 * warns and does not refuse: what is plugged in may be more than the surface has said (docs/M0-AUDIT.md 32) */
static void sampling_hear(void)
{
    const int t = C.trk;
    if (T()->type == TY_KIT) {                          /* (a kit has no input of its own to hear: its pads record what the wheel chose) */
        say("Press a pad to record into it");
        return;
    }
    if (T()->ain) {
        if (cmd(FC_ROUTE, -1, -1, PT_AUDIO_IN, 4 * t + PT_AU_IN, 0, 0))
            msg("INPUT", "NOT HEARD");
        return;
    }
    if (C.rec_src > RS_TRACK) {
        toast("A TRACK", "IS HEARD");
        say("That track is heard already. Choose the input with the wheel to hear it through this track");
        return;
    }
    if (C.rec_src == RS_MIX) {
        toast("THE MIX", "IS HEARD");
        say("The mix is heard already. Choose the input with the wheel to hear it through this track");
        return;
    }
    if (rc_jack(0) == 0 && rc_jack(1) != 1 && C.now >= C.howl_until) {
        C.howl_until = C.now + 4000u;
        toast("HOWL RISK", "PRESS: YES");
        say("The Move's own speaker is playing beside its microphone, and hearing the input can howl. Turn the volume down or plug headphones in. Press again to hear it anyway");
        return;
    }
    C.howl_until = 0;
    if (cmd(FC_ROUTE, -1, -1, PT_AUDIO_IN, 4 * t + PT_AU_IN, 1, (float)rec_side()))
        msg("INPUT", "HEARD");
}
/* a recording seen under way, by whoever began it: when it is over, what came of it is shown and said */
static void rec_watch(void)
{
    const fd_rec *q = rc_get();
    const fd_clip *cl;
    char b[20];
    if (c_rec_busy()) {
        if (!C.rec_seen)
            C.rec_seen = 1, C.rec_wt = q->t & (FD_NT - 1), C.rec_wc = q->c & (FD_NC - 1), C.rec_au = P.t[C.rec_wt].clip[C.rec_wc].au;
        return;
    }
    if (!C.rec_seen)
        return;
    C.rec_seen = 0;
    if (P.t[C.rec_wt].type == TY_KIT) {                 /* a kit's pad: it holds the recording, or the recording came to nothing */
        const int kp = q->slot & (FD_NPAD - 1);
        if (q->dead) {
            msg("NOTHING", "RECORDED");
            return;
        }
        snprintf(b, sizeof b, "%.10s", c_pad_name(C.rec_wt, kp));
        toast("RECORDED", b);
        say("Recorded into pad %d, %s", kp + 1, b);
        return;
    }
    cl = &P.t[C.rec_wt].clip[C.rec_wc];
    if (!cl->au || cl->au == C.rec_au) {
        msg("NOTHING", "RECORDED");
        return;
    }
    if (cl->len % 16 == 0) snprintf(b, sizeof b, "%d BAR%s", cl->len / 16, cl->len == 16 ? "" : "S");
    else snprintf(b, sizeof b, "%d STEP%s", cl->len, cl->len == 1 ? "" : "S");
    toast("RECORDED", b);
    if (cl->len % 16 == 0) say("Recorded %d bar%s into clip %d of track %d", cl->len / 16, cl->len == 16 ? "" : "s", C.rec_wc + 1, C.rec_wt + 1);
    else say("Recorded %d step%s into clip %d of track %d", cl->len, cl->len == 1 ? "" : "s", C.rec_wc + 1, C.rec_wt + 1);
}

/* ------------------------------------------------------------------ Grab (docs/DESIGN.md 10, docs/M0-AUDIT.md 99)
 * Shift + Sampling: what the engine played is always kept, and the last bars of it go onto a pad. The wheel says how
 * many bars; a kit's pad pressed takes them; on a sampler or an audio track a press of the wheel or any pad does */
static void grab_leave(void)
{
    C.grab = 0;
    say_view();
}
static void grab_toggle(void)
{
    const int ty = T()->type;
    if (C.grab) {
        grab_leave();
        return;
    }
    if (ty != TY_KIT && ty != TY_SAMPLER && ty != TY_AUDIO) {
        toast("NO PLACE", "FOR A SOUND");
        say("Grab puts what was just played onto a kit's pad, a sampler or an audio track's clip. Track %d is none of those", C.trk + 1);
        return;
    }
    if (C.sampling)
        sampling_leave();
    C.ov = OV_NONE, C.mixer = 0, C.mix_from = 0, C.trig_view = 0, C.pads_view = 0, C.tset = 0, C.loop_latch = 0, C.mapv = 0, C.mode = MODE_NOTE;
    memset(C.step, 0, sizeof C.step);
    C.grab = 1, C.toast_until = 0, C.pop = POP_NONE;
    say_view();
}
static void grab_go(int place)
{
    const fd_track *k = T();
    if (C.grab_ask)
        return;
    if (k->type == TY_SAMPLER)
        place = 0;
    else if (k->type == TY_AUDIO) {                     /* a place of the track's sixteen that no clip plays, as a recording takes */
        int used = 0, i;
        for (i = 0; i < FD_NC; i++)
            if (k->clip[i].au)
                used |= 1 << (k->clip[i].au - 1);
        for (place = -1, i = 0; i < 16 && place < 0; i++)
            if (!(used >> i & 1))
                place = i;
        if (place < 0) {
            toast("NOT DONE", "");
            say("Every sound of that track is played by a clip: empty one first");
            return;
        }
    }
    C.grab_ask = 1 + place, C.grab_place = place, C.grab_t = C.trk, C.grab_bars = 1 << (C.set_grab & 3);
}
static void grab_pad(int pad)
{
    if (T()->type == TY_KIT) {
        const int pitch = c_pad_pitch(C.trk, pad), kp = pitch - 36;
        if (pitch < 0 || kp < 0 || kp >= FD_NPAD)
            return;
        cmd(FC_PAD_SELECT, C.trk, -1, kp, 0, 0, 0);
        grab_go(kp);
    } else
        grab_go(0);
}
static void grab_turn(int d)
{
    const int was = C.set_grab;
    C.set_grab = clampi(C.set_grab + d, 0, 3);
    if (was != C.set_grab)
        setup_say(ST_GRAB);
}
void c_grab_done(int ok, int bars, const char *err)
{
    const int t = C.grab_t & (FD_NT - 1);
    const fd_track *k = &P.t[t];
    char b[12];
    if (!ok) {
        toast("NOT DONE", "");
        say("%s", err && err[0] ? err : "That could not be grabbed");
        return;
    }
    C.grab = 0;
    snprintf(b, sizeof b, "%d BAR%s", bars, bars == 1 ? "" : "S");
    if (k->type == TY_AUDIO) {
        keep("GRAB");
        clipx(FC_AUDIO_CLIP, t, k->clip_sel, 0, C.grab_place, 0, 0);
    }
    toast("GRABBED", b);
    if (k->type == TY_KIT) say("The last %d bar%s on pad %d", bars, bars == 1 ? " is" : "s are", C.grab_place + 1);
    else if (k->type == TY_AUDIO) say("The last %d bar%s in clip %d", bars, bars == 1 ? " is" : "s are", k->clip_sel + 1);
    else say("The last %d bar%s the sampler's sound", bars, bars == 1 ? " is" : "s are");
}

int c_route_text(const fd_target *g, char *num, char *sp)
{
    if (g->track < 0 || g->track >= FD_NT)              /* a strip's macro (FD_NT + s, 248): no track's to read (258) */
        return 0;
    const fd_track *k = &P.t[g->track];
    const int notes = g->p->id == RT_NOTES;
    const unsigned m = (notes ? k->evs : k->outs) & ~(1u << g->track) & 0xffu, mst = !notes && (!k->nomst || !m);
    char n[16] = "", s[64] = "";
    int u, many = (int)mst, i = 0;
    if (g->dv != DV_ROUTE || (g->p->id != RT_OUT && !notes))
        return 0;
    for (u = 0; u < FD_NT; u++)
        many += (int)(m >> u & 1);
    if (many < 2)                                       /* one place: its name, as the knob's list has it */
        return 0;
    if (mst)
        snprintf(n, sizeof n, "M"), snprintf(s, sizeof s, "the master and track%s", many > 2 ? "s" : "");
    else
        snprintf(s, sizeof s, "tracks");
    for (u = 0; u < FD_NT; u++)
        if (m >> u & 1) {
            const size_t ln = strlen(n), ls = strlen(s);
            i++;
            snprintf(n + ln, sizeof n - ln, "%s%d", ln ? "+" : "", u + 1);
            snprintf(s + ls, sizeof s - ls, "%s%d", i == 1 ? " " : i == many - (int)mst ? " and " : ", ", u + 1);
        }
    snprintf(num, 16, "%s", n), snprintf(sp, 64, "%s: %s", g->p->name, s);
    return 1;
}

int c_tone_pair(const fd_target *g, char *num, char *sp)
{
    if (g->track < 0 || g->track >= FD_NT)              /* a strip's macro (FD_NT + s, 248): no track's to read (258) */
        return 0;
    const fd_track *k = &P.t[g->track];
    const fd_param *q;
    char u[8], n1[16], n2[16], s1[64];
    if (g->trig || g->dv != DV_SOUND || g->p->id != TN_RB1 || k->type != TY_SYNTH || k->engine != EN_TONE || !(q = dev_param(g->d, TN_RB2)))
        return 0;
    par_text(g->p, k->synth[TN_RB1], n1, u, s1), par_text(q, k->synth[TN_RB2], n2, u, s1);
    snprintf(num, 16, "%.7s %.7s", n2, n1), snprintf(sp, 64, "Ratio B, B 2 %s, B 1 %s", n2, n1);    /* B2 first, as FIZZ and the Digitone show the pair: it is the one that steps first */
    return 1;
}

/* a value's label on the screen: its own, but SCOPE's in a kind that gives it a meaning of its own: its SHAPE in FEVER
 * DREAM is its SCENE (docs/M0-AUDIT.md 166), and so on, by the engine's table (devices.c fd_sc_label: docs/mockups/fx/NOTES.md) */
const char *c_par_label(const fd_target *g)
{
    const int s = DV_INS_SLOT(g->dv);
    const char *w;
    if (s >= 0 && g->track >= 0 && g->track < FD_NT && P.t[g->track].ins[s] == IN_SCOPE && (w = fd_sc_label((int)lroundf(P.t[g->track].insp[s][SC_KIND]), g->p->id)))
        return w;
    return g->p->label;
}
/* EVIL GENIUS: a chord on a pitch moves by whole octaves, so its DEPTH is worded as the RANGE it is ("UP 2", docs/DEVICES-PLAN.md 5.5) */
int c_ev_range(const fd_target *g, float v, char *num, char *sp)
{
    if (g->track < 0 || g->track >= FD_NT)              /* a strip's macro (FD_NT + s, 248): no track's to read (258) */
        return 0;
    const fd_track *k = &P.t[g->track];
    int j, r;
    if (g->dv == DV_SOUND && k->type == TY_SYNTH && k->engine == EN_QUARTET && g->p->id == QT_DTIME && k->synth[QT_DSYNC] >= 0.5f) {
        snprintf(num, 16, "%s", qt_div_name(v, 0)), snprintf(sp, 64, "Delay Time: %s", qt_div_name(v, 1));   /* (QUARTET's TIME with SYNC: a part of a beat, review D5) */
        return 1;
    }
    if (DV_INS_SLOT(g->dv) >= 0 && k->ins[DV_INS_SLOT(g->dv)] == IN_SCOPE && g->p->id == SC_TIME && k->insp[DV_INS_SLOT(g->dv)][SC_SYNC] >= 0.5f) {
        snprintf(num, 16, "%s", qt_div_name(v, 0)), snprintf(sp, 64, "Time: %s", qt_div_name(v, 1));     /* SCOPE's TIME with SYNC: a part of a beat (10.12) */
        return 1;
    }
    if (DV_INS_SLOT(g->dv) >= 0 && k->ins[DV_INS_SLOT(g->dv)] == IN_SCOPE && g->p->id == SC_SHAPE) {     /* SCOPE's SHAPE: the kind's own three words (10.11) */
        const int kind = (int)lroundf(k->insp[DV_INS_SLOT(g->dv)][SC_KIND]), i = (int)lroundf(v);
        const char *w = fd_sc_shape(kind, i);
        snprintf(num, 16, "%s", w), snprintf(sp, 64, "%s: %s", kind == SC_FEVER ? "Scene" : kind == SC_LIGHT ? "Light" : kind == SC_ZOE ? "Loop" : "Shape", w);      /* (FEVER DREAM's SHAPE is its SCENE: docs/M0-AUDIT.md 166; LIGHTHOUSE's its LIGHT: 169) */
        return 1;
    }
    if (DV_INS_SLOT(g->dv) >= 0 && k->ins[DV_INS_SLOT(g->dv)] == IN_SCOPE && g->p->id == SC_ART && (int)lroundf(k->insp[DV_INS_SLOT(g->dv)][SC_KIND]) == SC_LIGHT) {
        const char *w = fd_sc_art(SC_LIGHT, (int)lroundf(v));      /* LIGHTHOUSE's ART is its FILM (169) */
        snprintf(num, 16, "%s", w), snprintf(sp, 64, "Film: %s", w);
        return 1;
    }
    if (DV_INS_SLOT(g->dv) >= 0 && k->ins[DV_INS_SLOT(g->dv)] == IN_SCOPE && (int)lroundf(k->insp[DV_INS_SLOT(g->dv)][SC_KIND]) == SC_ZOE) {      /* ZOETROPE's own words (170) */
        static const char *const RN[5] = { "1/4X", "1/2X", "1X", "2X", "4X" }, *const RS[5] = { "a quarter", "half", "normal", "double", "4 times" };
        if (g->p->id == SC_ART) {
            const char *w = fd_sc_art(SC_ZOE, (int)lroundf(v));
            snprintf(num, 16, "%s", w), snprintf(sp, 64, "Cut: %s", w);
            return 1;
        }
        if (g->p->id == SC_PAL) {
            const char *w = fd_sc_pal(SC_ZOE, (int)lroundf(v));
            snprintf(num, 16, "%s", w), snprintf(sp, 64, "Palette: %s", w);
            return 1;
        }
        if (g->p->id == SC_TRIG) {
            const int i = (int)lroundf(v);
            snprintf(num, 16, "%s", FD_ZOEHIT[i < 0 ? 0 : i > 3 ? 3 : i]), snprintf(sp, 64, "Hits: %s", num);
            return 1;
        }
        if (g->p->id == SC_GAIN) {
            snprintf(num, 16, "%dX", 1 << fd_zoe_pixel(v)), snprintf(sp, 64, "Pixel: size %d", 1 << fd_zoe_pixel(v));
            return 1;
        }
        if (g->p->id == SC_CHAN) {
            const int n = fd_zoe_morph(v);
            snprintf(num, 16, n > 1 ? "%d BARS" : "%d BAR", n), snprintf(sp, 64, n > 1 ? "Morph: %d bars" : "Morph: %d bar", n);
            return 1;
        }
        if (g->p->id == SC_SPEED) {
            snprintf(num, 16, "%s", RN[fd_zoe_rate(v)]), snprintf(sp, 64, "Speed: %s", RS[fd_zoe_rate(v)]);
            return 1;
        }
        if (g->p->id == SC_EVOLVE) {
            const int n = fd_zoe_every(v);
            if (!n) snprintf(num, 16, "OFF"), snprintf(sp, 64, "Evolve: Off");
            else snprintf(num, 16, n > 1 ? "%d BARS" : "%d BAR", n), snprintf(sp, 64, n > 1 ? "Evolve: every %d bars" : "Evolve: every bar", n);
            return 1;
        }
    }
    if (g->dv != DV_SOUND || k->type != TY_SYNTH || k->engine != EN_EVIL || g->p->id < EV_PAL0 || g->p->id >= EV_OSC0 || (g->p->id - EV_PAL0) % EVP_N != EVP_DEPTH)
        return 0;
    j = (g->p->id - EV_PAL0) / EVP_N;
    if ((int)lroundf(k->synth[EV_PAL(j, EVP_WAVE)]) < EVW_OCT || !ev_to_pitch((int)lroundf(k->synth[EV_PAL(j, EVP_TO)])))
        return 0;
    r = ev_range(v * 2.0f - 1.0f);
    if (r)
        snprintf(num, 16, "%s %d", r > 0 ? "UP" : "DOWN", r < 0 ? -r : r), snprintf(sp, 64, "PAL %d Range: %s %d octave%s", j + 1, r > 0 ? "up" : "down", r < 0 ? -r : r, r == 1 || r == -1 ? "" : "s");
    else
        snprintf(num, 16, "OFF"), snprintf(sp, 64, "PAL %d Range: off", j + 1);
    return 1;
}

static float step_value(const fd_param *p, float cur, int d, int i)
{
    const int fine = c_shift();
    int div, n;
    if (p->kind == K_CONT)
        return clampf(cur + (float)d * (fine ? 0.0005f : 0.005f), 0, 1);
    div = p->kind == K_INT ? (p->max - p->min > 16 ? (fine ? 4 : 1) : 4) : 6;
    C.acc[i] += d;
    n = C.acc[i] / div;
    C.acc[i] -= n * div;
    return clampf(cur + (float)n, p->min, p->max);
}

static void arp_edit(int what, int d);
static void ev_own_edit(int what, int d);
/* EQ 8 on the Move (docs/DEVICES-PLAN.md 10.7): its first page is the chosen band, BAND, ON, TYPE, FREQ, GAIN, Q, then
 * SCALE and OUT; the band's FREQ and GAIN are values in the first set (macros reach them), numbers of its block in the
 * second. Each turn said as "Band 3, bell, 2.4 kilohertz, plus 3 dB" */
int c_sx_e8(void);
/* EQ 8's first page in front, a track's or a strip's: *t the track (or FD_PT_STRIP), *sl the slot (or place); 0 none (232) */
static int e8_here(int *t, int *sl)
{
    const int x = c_sx_e8();
    if (x >= 0)
        return *t = FD_PT_STRIP(x >> 4), *sl = x & 15, 1;
    *t = C.trk, *sl = c_e8(C.trk);
    return *sl >= 0;
}
int c_e8(int t)                                         /* the effect's slot when EQ 8's first page is in front, else -1 */
{
    const int sl = DV_INS_SLOT(C.dev[t]);
    if (C.ov || !C.indev[t] || sl < 0 || P.t[t].ins[sl] != IN_EQ8 || C.mode != MODE_NOTE || C.mixer || C.tset || C.trig_view || C.pads_view)
        return -1;
    return C.page[t][C.dev[t]] == 0 ? sl : -1;
}
/* PULSE GATE's page (docs/mockups/fx/NOTES.md): its PATTERN is on the step buttons, lit where a step lets the sound
 * through. A quick click opens or shuts that step, at its release; a hold is the clip's step, as anywhere (its locks
 * by the knobs), and Shift, Copy, Delete and pads held do what they do elsewhere */
int c_pgate(int t)
{
    const int sl = DV_INS_SLOT(C.dev[t]);
    if (LO_STRIP() || C.ov || !C.indev[t] || sl < 0 || P.t[t].ins[sl] != IN_GATE || C.mode != MODE_NOTE || C.mixer || C.tset || C.trig_view || C.pads_view || c_loop_mode())
        return -1;
    return sl;
}
/* STUTTER's page (docs/mockups/fx/NOTES.md, the owner's answer): a pad held catches the sound and loops it, letting go
 * lets the sound back; with LATCH on, a press turns HOLD on or off and letting go does nothing. Any of the 32 pads,
 * and while the page is in front they play no notes; elsewhere the pads are as they always are. A pad's release is
 * STUTTER's if its press was, wherever the Move has gone since */
int c_stut(int t)
{
    const int sl = DV_INS_SLOT(C.dev[t]);
    if (LO_STRIP() || C.ov || !C.indev[t] || sl < 0 || P.t[t].ins[sl] != IN_STUTTER || C.mode != MODE_NOTE || C.mixer || C.tset || C.trig_view || C.pads_view || c_loop_mode() || C.grab || C.sampling)
        return -1;
    return sl;
}
static uint32_t g_stut_pads;                            /* the pads held down on STUTTER's page */
static struct { int8_t t; uint32_t id; } g_stut_of[32];     /* .. and whose each is: a track and the STUTTER's own id, so that it is
                                                         * found where it is when the pad is let go (moved; another pad on another
                                                         * STUTTER meanwhile), and nothing is when it is gone */
static void stut_set(int t, int sl, int on)
{
    param(t, DV_OF_SLOT(sl), 0, on ? 1.0f : 0.0f, -1);
    toast("STUTTER", on ? "ON" : "OFF");
    say("Stutter %s", on ? "on" : "off");
}
static void stut_pad(int t, int sl, int pad)
{
    const int on = P.t[t].insp[sl][0] > 0.5f, latch = P.t[t].insp[sl][1] > 0.5f;
    g_stut_pads |= 1u << (pad & 31);
    g_stut_of[pad & 31].t = (int8_t)t, g_stut_of[pad & 31].id = P.t[t].id_ins[sl];
    if (latch)
        stut_set(t, sl, !on);
    else if (!on)
        stut_set(t, sl, 1);
}
static int stut_pad_up(int pad)                         /* 1: the pad was STUTTER's */
{
    const uint32_t b = 1u << (pad & 31);
    const int t = g_stut_of[pad & 31].t;
    const uint32_t id = g_stut_of[pad & 31].id;
    int i, sl;
    if (!(g_stut_pads & b))
        return 0;
    g_stut_pads &= ~b;
    for (i = 0; i < 32; i++)
        if ((g_stut_pads >> i & 1u) && g_stut_of[i].t == t && g_stut_of[i].id == id)
            return 1;                                   /* another pad still holds the same one */
    for (sl = 0; sl < FD_NINS && id; sl++)
        if (P.t[t].id_ins[sl] == id && P.t[t].ins[sl] == IN_STUTTER) {
            if (P.t[t].insp[sl][1] <= 0.5f && P.t[t].insp[sl][0] > 0.5f)
                stut_set(t, sl, 0);                    /* the last pad on it let go, without LATCH: the sound comes back */
            break;
        }
    return 1;
}
int c_stut_held(int pad) { return (g_stut_pads >> (pad & 31)) & 1u; }
static void note_step_down(int i);
/* a step pressed on PULSE GATE's page where no clip's step is under it (an audio track, a dead step): only the
 * pattern's, so it is kept here and not as C.step's press, which c_held_steps would count as a held clip step (a
 * knob turned during it would go to a lock nobody can have). When it went down; 0: not down */
static uint32_t g_pg_dn[16];
static void pg_step_down(int i)
{
    const int t = C.trk;
    if (P.t[t].type == TY_AUDIO || c_step_dead(t, c_clip(), C.spage[t] * 16 + i)) {     /* (no clip's step under it: only the pattern's) */
        if (!C.copy.down && !C.del.down)
            g_pg_dn[i] = C.now ? C.now : 1;
        return;
    }
    note_step_down(i);
}
static void pg_step_up(int i)
{
    const int t = C.trk, sl = c_pgate(t);
    btn *b = &C.step[i];
    const int own = g_pg_dn[i] && C.now - g_pg_dn[i] < FD_HOLD_MS;     /* the pattern's own press, let go inside the window */
    g_pg_dn[i] = 0;
    if (((b->down && !b->used && !b->held) || own) && sl >= 0) {   /* a quick click: that step opened or shut */
        const int pat = ((int)lroundf(P.t[t].insp[sl][6]) & 0xFFFF) ^ (1 << i), open = pat >> i & 1;
        char w[12];
        keep("PATTERN");
        param(t, DV_OF_SLOT(sl), 6, (float)pat, -1);
        g_keep = 0;
        snprintf(w, sizeof w, "STEP %d", i + 1);
        toast(w, open ? "OPEN" : "SHUT");
        say("Step %d %s", i + 1, open ? "open" : "shut");
    }
    b->down = b->held = b->used = 0;
}
static const char *const E8_KNOB[8] = { "BAND", "ON", "TYPE", "FREQ", "GAIN", "Q", "SCALE", "OUT" };
/* EQ 8 on a track (t 0..7, sl its slot) or on a strip's place (t FD_PT_STRIP(s), sl the place: docs/M0-AUDIT.md 232) */
static int16_t *e8B(int t, int sl) { return t >= FD_PT_STRIP(0) ? m_sx_blob(&P, t - FD_PT_STRIP(0), sl) : P.t[t].iblob[sl]; }
static float *e8V(int t, int sl) { return t >= FD_PT_STRIP(0) ? m_sx_vals(&P, t - FD_PT_STRIP(0), sl) : P.t[t].insp[sl]; }
static int e8DV(int t, int sl) { return t >= FD_PT_STRIP(0) ? m_sx_dv(&P, t - FD_PT_STRIP(0), sl) : DV_OF_SLOT(sl); }
static void e8_band_of(int t, int sl, int *b, float *f, float *g)
{
    const int16_t *B = e8B(t, sl);
    const int set = B[E8_MODE] && B[E8_EDIT] ? 1 : 0, k = B[E8_BAND] & 7;
    *b = set * 8 + k;
    *f = set ? 20.0f * powf(2.0f, (float)B[E8_B(*b, E8_FREQ)] / 1200.0f) : 20.0f * powf(1000.0f, e8V(t, sl)[k]);
    *g = set ? (float)B[E8_B(*b, E8_GAIN)] / 100.0f : -15.0f + 30.0f * e8V(t, sl)[8 + k];
}
void c_e8_text(int t, int sl, int i, char *num, int nn, char *unit, int nu, char *sp, int ns)    /* knob i of the band page, as the card and the voice have it */
{
    const int16_t *B = e8B(t, sl);
    int b;
    float f, g;
    char fs[24];
    e8_band_of(t, sl, &b, &f, &g);
    const int ty = B[E8_B(b, E8_TYPE)] < 0 || B[E8_B(b, E8_TYPE)] >= E8T_N ? E8T_BELL : B[E8_B(b, E8_TYPE)];
    unit[0] = 0;
    if (f >= 1000) snprintf(fs, sizeof fs, "%.1f kilohertz", (double)(f / 1000)); else snprintf(fs, sizeof fs, "%.0f hertz", (double)f);
    switch (i) {
    case 0: snprintf(num, (size_t)nn, "%d", (b & 7) + 1); break;
    case 1: snprintf(num, (size_t)nn, "%s", B[E8_B(b, E8_ON)] ? "ON" : "OFF"); break;
    case 2: snprintf(num, (size_t)nn, "%s", FD_E8_TYPE[ty]); break;
    case 3: if (f >= 1000) snprintf(num, (size_t)nn, "%.1f", (double)(f / 1000)), snprintf(unit, (size_t)nu, "KHZ"); else snprintf(num, (size_t)nn, "%.0f", (double)f), snprintf(unit, (size_t)nu, "HZ"); break;
    case 4: snprintf(num, (size_t)nn, "%+.1f", (double)g), snprintf(unit, (size_t)nu, "DB"); break;
    case 5: snprintf(num, (size_t)nn, "%.2f", (double)B[E8_B(b, E8_Q)] / 100.0); break;
    case 6: snprintf(num, (size_t)nn, "%d", B[E8_SCALE]), snprintf(unit, (size_t)nu, "%%"); break;
    default: snprintf(num, (size_t)nn, "%+.1f", (double)B[E8_OUT] / 100.0), snprintf(unit, (size_t)nu, "DB"); break;
    }
    if (i == 6)
        snprintf(sp, (size_t)ns, "Scale %d percent", B[E8_SCALE]);
    else if (i == 7)
        snprintf(sp, (size_t)ns, "Out %+.1f dB", (double)B[E8_OUT] / 100.0);
    else if (i == 5)
        snprintf(sp, (size_t)ns, "Band %d, Q %.2f", (b & 7) + 1, (double)B[E8_B(b, E8_Q)] / 100.0);
    else {
        const int cut = ty <= E8T_LC48 || ty >= E8T_HC12 || ty == E8T_NOTCH;
        char tl[16];
        int j;
        snprintf(tl, sizeof tl, "%s", FD_E8_TYPE[ty]);
        for (j = 1; tl[j]; j++) tl[j] = (char)(tl[j] >= 'A' && tl[j] <= 'Z' ? tl[j] - 'A' + 'a' : tl[j]);
        tl[0] = (char)(tl[0] - 'A' + 'a');
        if (!B[E8_B(b, E8_ON)])
            snprintf(sp, (size_t)ns, "Band %d, %s, off", (b & 7) + 1, tl);
        else if (cut)
            snprintf(sp, (size_t)ns, "Band %d, %s, %s", (b & 7) + 1, tl, fs);
        else
            snprintf(sp, (size_t)ns, "Band %d, %s, %s, %s %.1f dB", (b & 7) + 1, tl, fs, g < 0 ? "minus" : "plus", (double)fabsf(g));
    }
}
static void e8_card(int t, int sl, int i)
{
    char num[24], unit[8], sp[96];
    const int16_t *B = e8B(t, sl);
    int b;
    float f, g, u;
    c_e8_text(t, sl, i, num, sizeof num, unit, sizeof unit, sp, sizeof sp);
    e8_band_of(t, sl, &b, &f, &g);
    u = i == 0 ? (float)(b & 7) / 7 : i == 1 ? (float)(B[E8_B(b, E8_ON)] != 0) : i == 2 ? (float)B[E8_B(b, E8_TYPE)] / (E8T_N - 1) : i == 3 ? log10f(f / 20) / 3
      : i == 4 ? (g + 15) / 30 : i == 5 ? log10f((float)B[E8_B(b, E8_Q)] / 10) / log10f(180) : i == 6 ? (float)(B[E8_SCALE] + 200) / 400 : (float)(B[E8_OUT] + 1200) / 2400;
    pop_text(E8_KNOB[i], num, unit, clampf(u, 0, 1));      /* (its place along its way, under the number) */
    say("%s", sp);
}
static void e8_blob(int t, int sl, int a, int v) { cmdq(FC_DEV_BLOB, t >= FD_PT_STRIP(0) ? C.trk : t, -1, e8DV(t, sl), a, v, 0, 0, 0, 0); }
static void e8_knob(int i, int d)
{
    int t, sl;
    const int dv = (e8_here(&t, &sl), e8DV(t, sl)), tt = t >= FD_PT_STRIP(0) ? C.trk : t;
    const int16_t *B = e8B(t, sl);
    int b;
    float f, g;
    e8_band_of(t, sl, &b, &f, &g);
    if (i <= 2) {                                       /* stepped: one in six clicks */
        int n;
        C.acc[i] += d, n = C.acc[i] / 6, C.acc[i] -= n * 6;
        if (!n)
            return;
        if (i == 0) e8_blob(t, sl, E8_BAND, clampi((B[E8_BAND] & 7) + n, 0, 7));
        else if (i == 1) e8_blob(t, sl, E8_B(b, E8_ON), n > 0);
        else e8_blob(t, sl, E8_B(b, E8_TYPE), clampi(B[E8_B(b, E8_TYPE)] + n, 0, E8T_N - 1));
    } else if (i == 3) {
        if (b < 8) param(tt, dv, b, clampf(e8V(t, sl)[b] + (float)d * (c_shift() ? 0.0005f : 0.003f), 0, 1), -1);
        else e8_blob(t, sl, E8_B(b, E8_FREQ), clampi(B[E8_B(b, E8_FREQ)] + d * (c_shift() ? 3 : 20), 0, 11959));
    } else if (i == 4) {
        if (b < 8) param(tt, dv, 8 + b, clampf(e8V(t, sl)[8 + b] + (float)d * (c_shift() ? 0.001f : 0.005f), 0, 1), -1);
        else e8_blob(t, sl, E8_B(b, E8_GAIN), clampi(B[E8_B(b, E8_GAIN)] + d * (c_shift() ? 3 : 15), -1500, 1500));
    } else if (i == 5)
    {
        const int was = B[E8_B(b, E8_Q)];
        int q = (int)lroundf((float)was * powf(2.0f, (float)d / (c_shift() ? 200.0f : 40.0f)));
        if (q == was) q = was + (d > 0 ? 1 : -1);       /* (never stuck: at least a hundredth a click) */
        e8_blob(t, sl, E8_B(b, E8_Q), clampi(q, 10, 1800));
    }
    else if (i == 6)
        e8_blob(t, sl, E8_SCALE, clampi(B[E8_SCALE] + d * (c_shift() ? 1 : 2), -200, 200));
    else
        e8_blob(t, sl, E8_OUT, clampi(B[E8_OUT] + d * (c_shift() ? 1 : 10), -1200, 1200));
    e8_card(t, sl, i);
}

static void enc_turned(int i, int d)
{
    fd_target g;
    char num[16], unit[8], sp[64];
    int hs[16], nh, k;
    float cur, nv;
    if (!C.ov && i < 2 && c_ev_own(C.trk) >= 0 && c_arp_held() >= 0) {     /* EVIL GENIUS's OWN, a step held: knob 1 its LENGTH, knob 2 its LOOP, one in three clicks */
        C.acc[i] += d;
        if (C.acc[i] / 3) {
            ev_own_edit(1 + i, C.acc[i] / 3);
            C.acc[i] -= C.acc[i] / 3 * 3;
        }
        return;
    }
    if (!C.ov && i == 0 && c_arp_front(C.trk) && c_arp_held() >= 0) {      /* an ARP's step held: knob 1 is its semitones, one in three clicks */
        C.acc[0] += d;
        if (C.acc[0] / 3) {
            arp_edit(1, C.acc[0] / 3);
            C.acc[0] -= C.acc[0] / 3 * 3;
        }
        return;
    }
    if (c_macs() && !C.ov && i < 8 && c_held_steps(0)) {        /* a macro has no locks: said, and nothing moves */
        use_held();
        say("Macros take no step locks");
        return;
    }
    if (e8_here(&(int){ 0 }, &(int){ 0 }) && !c_target(i, &g)) {     /* EQ 8's first page, a track's or a strip's (232): the chosen band */
        e8_knob(i, d);
        return;
    }
    if (C.ov == OV_NAME) {                              /* a name: knob 1 is the mark's letter, a letter in three clicks; knob 8 makes names up, one in six */
        int n;
        if (i != 0 && i != 7)
            return;
        C.acc[i] += d;
        n = C.acc[i] / (i ? 6 : 3);
        C.acc[i] -= n * (i ? 6 : 3);
        if (n && i == 0) name_letter(n);
        else if (n) name_made(n);
        return;
    }
    if (C.ov == OV_TOOLS) {                             /* the Tools belt: knob 1 is how much the tool in the middle does; the rest have no job */
        const int tool = c_tool_at(C.ov_sel);
        if (i == 0 && c_tool_has_amount(tool)) {
            char b[24];
            C.tool_amt[tool] = 1000 + clampi(C.tool_amt[tool] ? C.tool_amt[tool] - 1000 + d * (tool == TOOL_DENSITY ? 5 : 1) : TOOL_DEF[tool] + d * (tool == TOOL_DENSITY ? 5 : 1), TOOL_LO[tool], TOOL_HI[tool]);
            c_tool_text(tool, b, sizeof b);
            say("%s", b);
        }
        return;
    }
    if (C.ov == OV_PMENU) {                             /* the project's colour, a colour in six clicks */
        int n;
        if (i != 0 || C.ov_sel != 8)
            return;
        C.acc[0] += d;
        n = C.acc[0] / 6;
        C.acc[0] -= n * 6;
        if (n && clampi((P.col & 15) + n, 0, 15) != (P.col & 15)) {
            cmd(FC_PROJECT_COLOUR, -1, -1, clampi((P.col & 15) + n, 0, 15), 0, 0, 0);
            ov_say();
        }
        return;
    }
    if (C.ov == OV_MACRO) {                             /* how many macros: two more or fewer in six clicks */
        int n;
        if (i != 0 || C.ov_sel != 1)
            return;
        C.acc[0] += d;
        n = C.acc[0] / 6;
        C.acc[0] -= n * 6;
        if (n)
            mac_count(T()->nmac + 2 * n);
        return;
    }
    if (C.ov == OV_PATCH) {                             /* knob 1 is the chosen cable's depth */
        const int k = C.ov_sel & (QT_NCABLE - 1);
        float nv;
        if (i != 0 || C.ov_edit || !pt_plugged(k))
            return;
        nv = clampf(T()->synth[QT_C0 + 3 * k + 2] + (float)d * (c_shift() ? 0.001f : 0.005f), 0, 1);
        if (param(C.trk, DV_SOUND, QT_C0 + 3 * k + 2, nv, -1))
            say("Cable %d, %d percent", k + 1, (int)lroundf((nv * 2 - 1) * 100));
        return;
    }
    if (C.ov == OV_MODMAP) {                            /* knob 1 is how far the chosen value follows the modulator; never to nothing, which Delete does */
        const fd_map *m;
        const int src = C.fx_at & (FD_NMOD - 1);
        float nv;
        char w[24], sp[64], num[12];
        if (i != 0 || !(m = mm_at(C.ov_sel)))
            return;
        nv = clampf(m->a + (float)d * (c_shift() ? 0.002f : 0.01f), -1, 1);
        if (fabsf(nv) < 0.01f)                          /* under one percent is no mapping at all (cmd.c, FC_MAP): it stops at one percent, and from there steps past nothing to the other side (review A5) */
            nv = fabsf(m->a) > 0.0105f ? (m->a > 0 ? 0.01f : -0.01f) : d > 0 ? 0.01f : -0.01f;
        if (nv == m->a || !cmd(FC_MAP, C.trk, -1, m->param, ML_MOD + 16 * src, (int)m->inst, nv))
            return;
        map_where(C.trk, m, w, sizeof w, sp, sizeof sp);
        snprintf(num, sizeof num, "%+d", (int)lroundf(nv * 100.0f));
        say("%s to %s, %d percent", mod_name(src), sp, (int)lroundf(nv * 100.0f));
        return;
    }
    if (C.ov == OV_FXOPT && i == 0 && C.ov_sel >= 9 && C.ov_sel < fxopt_n()) {     /* EQ 8's switch: knob 1 turns it, one in six clicks */
        int n;
        C.acc[0] += d, n = C.acc[0] / 6, C.acc[0] -= n * 6;
        if (n)
            e8sw_step(C.ov_sel, n);
        return;
    }
    if (C.ov == OV_ROUTE) {                             /* knob 1 is the chosen place: right on, left off, in six clicks */
        int n;
        if (i != 0)
            return;
        C.acc[0] += d;
        n = C.acc[0] / 6;
        C.acc[0] -= n * 6;
        if (n)
            rt_set(C.ov_sel, n > 0);
        return;
    }
    if (C.ov == OV_PADFN || C.ov == OV_SETUP) {         /* knob 1 is the chosen row's value, with no click: a level by ones, a choice a place in six clicks */
        int n;
        if (i != 0 || (C.ov == OV_SETUP && setup_do(C.ov_sel)))
            return;
        if (C.ov == OV_PADFN && C.ov_sel == 1) {
            C.pf_level = clampi(C.pf_level + d, 1, 127);
            padfn_say(1);
            return;
        }
        C.acc[0] += d;
        n = C.acc[0] / 6;
        C.acc[0] -= n * 6;
        if (!n)
            return;
        if (C.ov == OV_SETUP) {
            setup_put(C.ov_sel, clampi(setup_get(C.ov_sel) + n, 0, setup_n(C.ov_sel) - 1));
            return;
        }
        {
            const int was = C.ov_sel == 0 ? C.pf_fixed : C.ov_sel == 2 ? C.pf_curve : C.pf_sens, to = clampi(was + n, 0, C.ov_sel == 0 ? 1 : 2);
            if (to == was)
                return;
            if (C.ov_sel == 0) C.pf_fixed = (uint8_t)to;
            else if (C.ov_sel == 2) C.pf_curve = (uint8_t)to;
            else C.pf_sens = (uint8_t)to;
            padfn_say(C.ov_sel);
        }
        return;
    }
    if (c_map_here() && !C.ov && !c_held_steps(0)) {   /* the mapping view: the knob is how far its value follows the source (a return's mixer page too, 293) */
        map_turn(i, d);
        return;
    }
    if (!c_target(i, &g))
        return;
    nh = c_held_steps(hs);
    if (nh)
        use_held();
    if (!nh && c_tone_pair(&g, num, sp)) {              /* FM TONE's RATIO B: the pair steps as one, B2 first and B1 each time B2 comes round */
        const fd_track *tk = &P.t[g.track];
        const int nb = (int)g.p->max + 1, b1 = (int)lroundf(tk->synth[TN_RB1]), b2 = (int)lroundf(tk->synth[TN_RB2]), was = b1 * nb + b2;
        int n, to;
        C.acc[i] += d;
        n = C.acc[i] / 4;
        C.acc[i] -= n * 4;
        to = clampi(was + n, 0, nb * nb - 1);
        C.pop = POP_ENC, C.pop_enc = i, C.pop_until = C.now + 1000u, C.pop_turn_until = C.now + 900u;
        if (to == was)
            return;
        if ((to % nb != b2 && !param(g.track, g.dv, TN_RB2, (float)(to % nb), -1)) || (to / nb != b1 && !param(g.track, g.dv, TN_RB1, (float)(to / nb), -1))) {
            refused();
            return;
        }
        c_tone_pair(&g, num, sp);
        say("%s", sp);
        return;
    }
    cur = c_target_get(&g);
    nv = step_value(g.p, cur, d, i);
    if (g.dv == DV_STRIP && g.p->id == KP + PS_ENTRY && nv > (float)m_insert_n(&P.t[g.track])) {   /* no further than past the last effect there is */
        nv = (float)m_insert_n(&P.t[g.track]);
        say(nv > 0 ? "That is past the last effect" : "The track has no effects to join after");
    }
    C.pop = POP_ENC, C.pop_enc = i, C.pop_until = C.now + 1000u, C.pop_turn_until = C.now + 900u;
    if (nv == cur)
        return;
    if (nh) {
        keep_once(g.trig ? "STEP VALUE" : "LOCK");
        for (k = 0; k < nh; k++) {
            if (g.trig) trig_set(hs[k], g.p->id, (int)lroundf(nv));
            else if (c_lo() >= FD_NT) {                 /* a strip's device: locked on the strip's own clip, by its id, as a pasted lock is (257) */
                if (!cmdq(FC_PARAM_SET, c_lo(), c_lo_sel(c_lo()), -1, g.p->id, hs[k], (int)sx_inst(c_lo() - FD_NT, g.dv), nv, 0, 0)) {
                    if (fd_cmd_rec_busy(&R)) {          /* (its clip being recorded into: said, at most once a second, and the turn stops: 465, 470) */
                        refused();
                        return;
                    }
                    if (R.code == FD_E_HELD_BY_MACRO) refused();
                    else msg("NO ROOM", "FOR LOCKS");
                } else if (g_keep) {                    /* (one step of undo for the turn, as param keeps a track's) */
                    if (g_keep_once)
                        C.edit_open = 1;
                    g_keep = 0;
                }
            } else if (g.dv == DV_STRIP ? !cmdq(FC_PARAM_SET, g.track, P.t[g.track].clip_sel, -1, g.p->id - KP, hs[k], (int)P.t[g.track].slot[P.t[g.track].pad_sel & (FD_NPAD - 1)].sid, nv, 0, 0)
                     : !param(g.track, g.dv, g.p->id, nv, hs[k])) {
                if (fd_cmd_rec_busy(&R)) {              /* (its clip being recorded into: said, at most once a second, and the turn stops: 465, 470) */
                    refused();
                    return;
                }
                if (R.code == FD_E_HELD_BY_MACRO) refused();
                else msg("NO ROOM", "FOR LOCKS");
            }
        }
    } else if (DV_SSEQ_S(g.dv) >= 0) {                 /* a strip's SEQ, no step held: its clip's values; a step's values want a step (257) */
        if (g.p->id < CL_SPEED) {
            say("Hold a step to set its %s", g.p->name);
            return;
        }
        keep_once("CLIP VALUE");
        if (!param(c_lo(), DV_SEQ, g.p->id, nv, -1)) {
            refused();
            return;
        }
    } else if (g.dv == DV_ROUTE) {
        /* A route. The knob steps over what the engine would refuse (the track itself, a loop, the wrong kind) to the
         * next thing it would take, and says why only when there is nothing further that way. Letting the input in
         * beside the Move's own speaker is warned of first, as in Sampling Mode: the next turn within four seconds does it */
        const int t = g.track, dir = nv > cur ? 1 : -1;
        const char *why = 0;
        int v, a = 0, b = 0, make = 0, done = 0;
        float n = 0;
        if (g.p->id == RT_FROM || g.p->id == RT_MON) {  /* where its input comes from, and when it is heard: one command for both */
            const int from = g.p->id == RT_FROM;
            v = (int)lroundf(nv);
            if (from && v == AF_TRACK + t)              /* (not itself: the next one that way) */
                v += dir;
            if (v < g.p->min || v > g.p->max)
                return;
            const int au = P.t[t].type == TY_AUDIO, was = (int)lroundf(cur), hears = v == MON_IN || (au && v == MON_AUTO), heard = was == MON_IN || (au && was == MON_AUTO);
            if (!from && hears && !heard && P.t[t].afrom <= 2 && rc_jack(0) == 0 && rc_jack(1) != 1 && C.now >= C.howl_until) {      /* (a track with notes lets its input in only at IN) */
                C.howl_until = C.now + 4000u;
                toast("HOWL RISK", "TURN AGAIN");
                say("The Move's own speaker is playing beside its microphone, and hearing the input can howl. Turn the volume down or plug headphones in. Turn again to hear it anyway");
                return;
            }
            if (!cmd(FC_AUDIO_FROM, t, -1, from ? v : -1, from ? -1 : v, 0, 0)) {
                refused();
                return;
            }
            C.toast_until = 0, C.howl_until = 0;
            nv = (float)v;
        } else {
        for (v = (int)lroundf(nv); v >= g.p->min && v <= g.p->max; v += dir) {
            route_ports(t, g.p->id, v, &a, &b, &make, &n);
            if (!(why = m_route_why(&P, a, b)))
                break;
        }
        if (why) {
            toast("NOT DONE", "");
            say("%s", why);
            return;
        }
        if (g.p->id == RT_IN && v > 0 && cur == 0 && rc_jack(0) == 0 && rc_jack(1) != 1 && C.now >= C.howl_until) {
            C.howl_until = C.now + 4000u;
            toast("HOWL RISK", "TURN AGAIN");
            say("The Move's own speaker is playing beside its microphone, and hearing the input can howl. Turn the volume down or plug headphones in. Turn again to hear it anyway");
            return;
        }
        done = cmd(FC_ROUTE, -1, -1, a, b, make, n);
        if (!done)
            return;
        while (g.p->id == RT_NOTES && !v && P.t[t].evs && cmd(FC_ROUTE, -1, -1, a, 4 * (m_route_first(P.t[t].evs) - 1) + PT_EV_IN, 0, 0))
            ;                                           /* OFF: its notes go to none of the tracks a page sent them to either (docs/M0-AUDIT.md 136) */
        nv = (float)v;
        C.toast_until = 0;                              /* (the warning, if it was up, has been answered) */
        if (g.p->id == RT_IN)
            C.howl_until = 0;
        }
    } else if (g.dv == DV_ZONE) {                       /* the chosen zone's number, or its group's: a step of undo for each turn begun */
        const fd_track *k = &P.t[g.track];
        const int grp = g.p->id >= ZPG;
        const float rv = g.p->id == ZP + ZF_PAN ? nv * 2 - 1 : g.p->id == ZPG + ZG_RFADE ? nv * 10 : nv;
        if (!k->nzone) {
            toast("NO ZONES", "");
            say("There are no zones yet: press the front to add a sound");
            return;
        }
        keep_once("ZONE");
        if (!clipx(FC_ZONE, g.track, -1, grp ? 3 : 0, grp ? (int)k->zone[k->zsel][ZF_GRP] : k->zsel, grp ? g.p->id - ZPG : g.p->id - ZP, rv))
            return;
    } else if (g.dv == DV_SHAPE) {                      /* the chord's shape: kept for this chord in this tuning and capo, as the page keeps it */
        if (!shape_set(g.track, g.p->id, (int)lroundf(nv)))
            return;
    } else if (g.dv == DV_CRP) {                        /* CHORALROOT's perform numbers, in its data as the page writes them: a step of undo for the turn */
        const int s = crp_slot(g.p->id), i = (g.p->id - CRB) % 8;
        keep_once("CHORALROOT");
        if (!cmdq(FC_DEV_BLOB, g.track, -1, DV_MFX1 + s, 2 + i, (int)lroundf(nv), 0, 0, 0, 0)) {
            refused();
            return;
        }
        g_keep = 0;
    } else if (g.dv == DV_MACRO) {                      /* one of the kit's macros: every value it holds moves with it. The one turned last is the one a mapping is made to */
        if (!cmd(FC_MACRO, g.track, -1, g.p->id, 0, 0, nv))
            return;
        C.map_src[ML_MAC] = g.p->id;
    } else if (g.dv == DV_STRIP) {                      /* the chosen pad's routing: named by its own id, as a page names it */
        if (!cmdq(FC_PARAM_SET, g.track, -1, -1, g.p->id - KP, -1, (int)P.t[g.track].slot[P.t[g.track].pad_sel & (FD_NPAD - 1)].sid, nv, 0, 0)) {
            refused();
            return;
        }
    } else if (g.d == dev_tumble()) {                   /* the sequencer's own: named by the device, as a page names it */
        if (!cmdq(FC_PARAM_SET, g.track, -1, -1, g.p->id, -1, (int)P.t[g.track].id_seq, nv, 0, 0)) {
            refused();
            return;
        }
    } else if (g.dv == DV_SEQ && g.p->id >= LN_LEN) {   /* a lane's: the first choice is "as the clip has it" */
        const int pad = P.t[g.track].pad_sel & (FD_NLANE - 1), v = (int)lroundf(nv);
        keep_once("LANE");
        clip(FC_LANE_SET, pad, g.p->id - LN_LEN, g.p->id == LN_LEN ? v : v - 1, 0);
    } else {
        const int evd = g.dv == DV_SOUND && P.t[g.track].type == TY_SYNTH && P.t[g.track].engine == EN_EVIL && g.p->id >= EV_PAL0 && g.p->id < EV_OSC0
                        && (g.p->id - EV_PAL0) % EVP_N == EVP_WAVE ? EV_PAL((g.p->id - EV_PAL0) / EVP_N, EVP_DEPTH) : -1;
        const float dwas = evd >= 0 ? P.t[g.track].synth[evd] : 0;
        const int sx = DV_RET_BUS(g.dv) >= 0 ? DV_RET_BUS(g.dv) : DV_SFX_S(g.dv) >= 0 ? DV_SFX_S(g.dv) : DV_SMIX_S(g.dv) >= 0 ? DV_SMIX_S(g.dv) : DV_SMOD_S(g.dv);
        if (g.dv == DV_SEQ && g.p->id >= CL_SPEED)
            keep_once("CLIP VALUE");
        if (sx >= 0 && DV_SMOD_S(g.dv) < 0 && Q.rec && Q.playing && Q.sx[sx].clip == (int)P.ssel[sx] && Q.sxcur[sx] >= 0) {     /* a strip's value with Record on and its clip playing: a lock on the step that plays, in the strip's clip (34 E) */
            keep_once("LOCK");
            if (!cmdq(FC_SLOCK, -1, -1, g.dv, sx, -1, g.p->id, nv, 0, 0)) {
                refused();
                return;
            }
            par_text(g.p, nv, num, unit, sp);
            say("Recording lock, %s", sp);
            return;
        }
        if (!param(g.track, g.dv, g.p->id, nv, sx >= 0 ? -2 : -1)) {     /* (a strip's value never records into the track's clip: 257) */
            refused();
            return;
        }
        if (evd >= 0 && P.t[g.track].synth[evd] != dwas) {     /* EVIL's OWN chosen: the shape drawn in and DEPTH set to 100 %, or OWN left and DEPTH back: said (review F7) */
            char dn[16], du[8], ds[64];
            par_text(g.p, nv, num, unit, sp);
            par_text(dev_param(g.d, evd), P.t[g.track].synth[evd], dn, du, ds);
            toast("DEPTH", dn);
            say("%s. %s, %s", sp, ds, (int)lroundf(nv) == EVW_OWN ? "the shape drawn in to bend" : "as it was");
            return;
        }
    }
    par_text(g.p, nv, num, unit, sp);
    if (c_ev_range(&g, nv, num, sp))
        unit[0] = 0;
    if (g.dv == DV_MIX && (C.mode == MODE_SESSION || C.mixer))
        say("Track %d %s", g.track + 1, sp);
    else if (nh == 1 && g.trig && c_lo() < FD_NT && c_laning(g.track)) {  /* LANES, a step held: whose value it is (docs/mockups/lanes-move, its words; never a strip's, 257) */
        const int st = hs[0] % 16 + 1, own = g.p->id == TG_RATCH || g.p->id == TG_CHANCE || g.p->id == TG_COND, pad = P.t[g.track].pad_sel & (FD_NPAD - 1);
        char w[64];
        int a, b;
        for (a = b = 0; sp[a] && b < (int)sizeof w - 9; a++) {  /* "Chance: 50%" as "CHANCE 50 PERCENT" */
            if (sp[a] == ':' && sp[a + 1] == ' ') continue;     /* (the name's colon only: a condition keeps its 1:2) */
            if (sp[a] == '%') b += snprintf(w + b, sizeof w - (size_t)b, " PERCENT");
            else w[b++] = (char)toupper((unsigned char)sp[a]);
        }
        w[b] = 0;
        if (!own) say("STEP %d, %s.", st, w);
        else if (m_pad_note(c_clip(), hs[0], pad) >= 0) say("%s, STEP %d, %s.", c_pad_name(g.track, pad), st, w);
        else say("%s HAS NO NOTE ON STEP %d. STEP %d, %s.", c_pad_name(g.track, pad), st, st, w);
    } else
        say(nh && !g.trig ? "Lock, %s" : Q.rec && Q.playing && R.result == 2 ? "Recording lock, %s" : "%s", sp);     /* (Record on and the clip playing: it is a lock on the step that plays, docs/M0-AUDIT.md 111) */
}

static void enc_turn(int i, int d)
{
    fd_target g;
    g_heldby = c_target(i, &g) ? c_mac_held(&g) : -1;  /* (so that a refusal names the macro that holds it) */
    g_heldby_t = g_heldby >= 0 ? g_owner(&g) : C.trk;   /* (.. by its owner's name: 295) */
    g_enc_now = i;
    enc_turned(i, d);
    g_enc_now = -1;
    g_heldby = -1;
}
static void volume_turn(int d)
{
    int hs[16], nh = c_held_steps(hs), ht = held_track(), hp = held_page(), i;
    char num[16];
    if (nh) {
        use_held();
        edit_steps(hs, nh, 0, d);
        return;
    }
    if (hp >= 0) {
        for (i = 0; i < 16; i++)
            hs[i] = hp * 16 + i;
        edit_steps(hs, 16, 0, d);
        return;
    }
    if (held_sx() >= 0) {                               /* a strip's button held: its level, as a track's (263) */
        const int s2 = held_sx();
        const fd_param *p = &dev_of(C.trk, DV_SMIX0 + s2)->par[0];
        const float nv = clampf(dev_get(C.trk, DV_SMIX0 + s2, 0) + (float)d * (c_shift() ? 0.001f : 0.005f), 0, 1);
        char num2[16], unit[8], sp[64];
        C.trkb[s2].used = C.trkb[s2].held = 1;
        param(C.trk, DV_SMIX0 + s2, 0, nv, -2);
        par_text(p, nv, num2, unit, sp);
        pop_text(s2 == 2 ? "MASTER" : s2 ? "RETURN B" : "RETURN A", num2, unit, nv);
        say("%s level: %s%s", sx_name(s2), num2, unit);
        return;
    }
    if (ht >= 0) {
        if (C.mode == MODE_NOTE)
            C.trkb[ht % 4].used = C.trkb[ht % 4].held = 1;
        else
            g_ms[ht * 2].used = g_ms[ht * 2].held = 1;
        level_pop(ht, d);
        return;
    }
    cmd(FC_MASTER, -1, -1, 0, 0, 0, clampf(P.master + (float)d * 0.005f, 0, 1));
    if (P.master < 0.0001f) snprintf(num, sizeof num, "-INF");
    else snprintf(num, sizeof num, "%+.1f", 20.0 * log10((double)(P.master * 1.25f) * (double)(P.master * 1.25f)));
    pop_text("MASTER", num, "DB", P.master);
    say("Master: %s decibels", num);
}

/* An ELASTICAT's slice lines, moved from the Move (docs/M0-AUDIT.md 128; the page drags them, 116). A pad held is a
 * slice sounding: the wheel moves the line that slice starts at, a two-hundredth of the loop a click and a thousandth
 * with Shift, kept between the lines either side; a press of the wheel puts it back where the count has it.
 * slice_held: the slice of the pad held on the chosen track, or -1 */
static int slice_held(void)
{
    const int t = C.trk;
    int pad, n, mach;
    if (C.mode != MODE_NOTE || C.ov || T()->type != TY_SYNTH || T()->engine != EN_ELASTI)
        return -1;
    mach = (int)lroundf(T()->synth[EL_MACH]), n = (int)lroundf(T()->synth[EL_SCOUNT]);
    if ((mach != ELM_SLICE && mach != ELM_POLY) || n < 2)
        return -1;
    for (pad = 0; pad < 32; pad++)
        if (C.padpitch[pad] >= 36 && C.padtrk[pad] == t)
            return (n <= 24 && C.padpitch[pad] >= 60 ? C.padpitch[pad] - 60 : C.padpitch[pad] - 36) % n;
    return -1;
}
static void slice_line(int sl, int d)
{
    const int t = C.trk, n = (int)lroundf(T()->synth[EL_SCOUNT]);
    float at;
    if (sl <= 0) {
        toast("SLICE 1", "IS THE START");
        say("Slice 1 starts where the loop does: it has no line to move");
        return;
    }
    if (d == 0) {
        if (cmd(FC_EL_CUT, t, -1, sl - 1, 0, 0, 0)) {
            toast("SLICE LINE", "BACK");
            say("Slice %d starts where the count puts it again, at %d percent", sl + 1, (int)lroundf(el_cut_at(T()->cut, n, sl) * 100));
        }
        return;
    }
    at = el_cut_at(T()->cut, n, sl) + (float)d * (c_shift() ? 0.001f : 0.005f);
    if (!cmd(FC_EL_CUT, t, -1, sl - 1, 0, 0, at < 0.001f ? 0.001f : at))
        return;
    C.sline_until = C.now + 1200u, C.sline = sl;
    say("Slice %d starts at %.1f percent", sl + 1, (double)(el_cut_at(T()->cut, n, sl) * 100));
}
/* an ARP's step: its kind and its semitones, said ("Step 3, tie, up 7") */
static void arp_say_step(int i)
{
    const int t = C.trk, sl = DV_MFX_SLOT(C.dev[t]), k = P.t[t].mblob[sl][i], tr = P.t[t].mblob[sl][16 + i];
    const int ml = (int)lroundf(P.t[t].mfxp[sl][11]);
    char b[24];
    if (tr) snprintf(b, sizeof b, ", %s %d", tr > 0 ? "up" : "down", tr > 0 ? tr : -tr);
    else b[0] = 0;
    say("Step %d, %s%s%s", i + 1, k >= 0 && k < 14 ? ARP_SAY[k] : "as played", b, i >= ml ? ", past the pattern's length" : "");
}
static void arp_edit(int what, int d)                   /* what 0: the held step's kind, by the wheel; 1: its semitones, by knob 1 */
{
    const int t = C.trk, sl = DV_MFX_SLOT(C.dev[t]), i = c_arp_held();
    int v;
    if (i < 0)
        return;
    v = what ? clampi(P.t[t].mblob[sl][16 + i] + d, -48, 48) : (P.t[t].mblob[sl][i] + d % 14 + 14) % 14;
    if (!C.arp_began)
        keep("PATTERN"), C.arp_began = 1;
    cmdq(FC_DEV_BLOB, t, -1, DV_MFX1 + sl, what ? 16 + i : i, v, 0, 0, 0, 0);
    g_keep = 0;
    arp_say_step(i);
}
/* EVIL GENIUS's OWN steps: on a pitch a step is said in semitones (a 24th of two octaves is 100 / 24 of its -100..100), else in percent */
static void ev_own_say(int t, int k, int i)
{
    const int16_t *o = P.t[t].sblob + k * EV_OWNN;
    const int x = o[i], len = ev_own_len(o), pitch = ev_to_pitch((int)lroundf(P.t[t].synth[EV_PAL(k, EVP_TO)]));
    const int n = pitch ? (int)lroundf((float)x * 24.0f / 100.0f) : x;
    char w[24];
    if (n) snprintf(w, sizeof w, "%s %d%s", n > 0 ? "plus" : "minus", n < 0 ? -n : n, pitch ? "" : " percent");
    else snprintf(w, sizeof w, "0");
    say("Step %d, %s%s", i + 1, w, i >= len ? ", past the length" : "");
}
static void ev_own_edit(int what, int d)                /* what 0: the held step's value, by the wheel; 1: LENGTH; 2: LOOP */
{
    const int t = C.trk, k = c_ev_own(t), i = c_arp_held();
    const int16_t *o;
    int pitch, v, len;
    if (k < 0 || i < 0)
        return;
    o = P.t[t].sblob + k * EV_OWNN, len = ev_own_len(o);
    pitch = ev_to_pitch((int)lroundf(P.t[t].synth[EV_PAL(k, EVP_TO)]));
    if (!C.arp_began)
        keep("OWN"), C.arp_began = 1;
    if (what == 0) {
        if (pitch)                                      /* a semitone a click */
            v = (int)lroundf((float)clampi((int)lroundf((float)o[i] * 24.0f / 100.0f) + d, -24, 24) * 100.0f / 24.0f);
        else                                            /* 5 % a click; with Shift, 1 % */
            v = clampi(o[i] + d * (c_shift() ? 1 : 5), -100, 100);
        cmdq(FC_DEV_BLOB, t, -1, DV_SOUND, k * EV_OWNN + i, v, 0, 0, 0, 0);
        g_keep = 0;
        ev_own_say(t, k, i);
        return;
    }
    if (what == 1) {
        v = clampi(len + d, 1, EV_OWNSTEPS);
        cmdq(FC_DEV_BLOB, t, -1, DV_SOUND, k * EV_OWNN + EV_OLEN, v, 0, 0, 0, 0);
        if (ev_own_loop(o) > v)
            g_keep = 0, cmdq(FC_DEV_BLOB, t, -1, DV_SOUND, k * EV_OWNN + EV_OLOOP, v, 0, 0, 0, 0);
        g_keep = 0;
        say("Length: %d step%s", v, v > 1 ? "s" : "");
        return;
    }
    v = clampi(ev_own_loop(o) + d, 1, len);
    cmdq(FC_DEV_BLOB, t, -1, DV_SOUND, k * EV_OWNN + EV_OLOOP, v, 0, 0, 0, 0);
    g_keep = 0;
    say(v == 1 ? "Loop: all of it" : "Loop: from step %d", v);
}
/* devices group 5 on the Move (docs/DEVICES-PLAN.md 2.4, 2.7, 2.8). CHORALROOT's front: steps 1 to 8 its chord keys */
static const char *const CR_KEY[8] = { "DIM", "MIN", "MAJ", "SUS", "6", "minor 7", "major 7", "9" };
static void cr_say(int t, int sl)
{
    const int keys = P.t[t].mblob[sl][0] & 255;
    char b[80] = "";
    int i, n = 0;
    for (i = 0; i < 8; i++)
        if (keys >> i & 1)
            n += snprintf(b + n, sizeof b - (size_t)n, "%s%s", n ? ", " : "", CR_KEY[i]);
    say("Chord keys: %s", n ? b : "none, a root alone");
}
static void cr_key(int t, int sl, int i, int down)      /* a chord key on a step: LOCK on, a press puts it down or up; off, it is down while held */
{
    const int lock = P.t[t].mfxp[sl][0] >= 0.5f, type = i < 4;
    int k = P.t[t].mblob[sl][0] & 255, on;
    if (!lock && !down && !(C.cr_down >> i & 1))
        return;
    if (down)                                           /* where it was pressed: let go there, wherever the Move is by then (second reader, 145) */
        C.cr_t = (uint8_t)t, C.cr_sl = (uint8_t)sl;
    on = lock ? !(k >> i & 1) : down;
    if (down)
        C.cr_down |= (uint8_t)(1u << i);
    else
        C.cr_down &= (uint8_t)~(1u << i);
    if (lock && !down)
        return;
    if (!on)
        k &= ~(1 << i);
    else if (type && lock && !(P.t[t].mfxp[sl][8] > 0.5f && (k & 15) && !((k & 15) & ((k & 15) - 1))))
        k = (k & ~15) | 1 << i;                         /* a type takes the other's place, unless SECRET allows the pair */
    else
        k |= 1 << i;
    keep("CHORD KEY");
    cmdq(FC_DEV_BLOB, t, -1, DV_MFX1 + sl, 0, k, 0, 0, 0, 0);
    if (type && on)
        cmdq(FC_DEV_BLOB, t, -1, DV_MFX1 + sl, 1, i, 0, 0, 0, 0);
    g_keep = 0;
    if (lock || down)
        cr_say(t, sl);
}
/* RAKE's front: the wheel is the pick, a turn adding speed either way; a press stops it dead (no step of undo: cmd.c) */
static void rake_push(int d)
{
    const int t = C.trk, sl = DV_MFX_SLOT(C.dev[t]);
    const int16_t *b = P.t[t].mblob[sl];
    cmdq(FC_DEV_BLOB, t, -1, DV_MFX1 + sl, 3, 0, 0, 0, 0, 0);
    cmdq(FC_DEV_BLOB, t, -1, DV_MFX1 + sl, 1, clampi(d, -8, 8) * 120, 0, 0, 0, 0);
    cmdq(FC_DEV_BLOB, t, -1, DV_MFX1 + sl, 0, (b[0] + 1) & 0x7fff, 0, 0, 0, 0);
}
static void rake_stop(void)
{
    const int t = C.trk, sl = DV_MFX_SLOT(C.dev[t]);
    cmdq(FC_DEV_BLOB, t, -1, DV_MFX1 + sl, 2, (P.t[t].mblob[sl][2] + 1) & 0x7fff, 0, 0, 0, 0);
    toast("RAKE", "STOPPED");
    say("Stopped");
}
/* GRIII's front: the wheel chooses the voice its steps show; a press mutes it or lets it play */
static const char *const GR_VOICE[4] = { "KICK", "SNARE", "HAT", "PERC" };
static void gr_say(int t, int sl)
{
    const int v = C.gr_voice & 3, len = clampi(P.t[t].mblob[sl][8 * v + 2], 1, 32), hits = (int)lroundf(P.t[t].mfxp[sl][v] / 255.0f * (float)len);
    say("%s, %d hits in %d steps%s", GR_VOICE[v], hits, len, P.t[t].mblob[sl][8 * v + 7] ? ", muted" : "");
}
static void gr_mute(void)
{
    const int t = C.trk, sl = DV_MFX_SLOT(C.dev[t]), v = C.gr_voice & 3, m = !P.t[t].mblob[sl][8 * v + 7];
    keep(m ? "MUTE" : "UNMUTE");
    cmdq(FC_DEV_BLOB, t, -1, DV_MFX1 + sl, 8 * v + 7, m, 0, 0, 0, 0);
    g_keep = 0;
    toast(GR_VOICE[v], m ? "MUTED" : "PLAYS");
    gr_say(t, sl);
}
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
static int sx_chain(int s, uint8_t *bx, int plist)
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
static const fd_dev *sx_mac_dev(int s);
const fd_dev *sxb_dev(int s, int box)
{
    return box == SXB_SEQ ? dev_of(C.trk, DV_SSEQ0 + s) : box == SXB_MACS ? sx_mac_dev(s) : sxb_mod(s, box) >= 0 ? dev_mod(P.sxm[s % 3].mod[sxb_mod(s, box)]) : m_sx_dev(&P, s, (box - 1) & 3);
}
uint8_t *sxb_pg(int s, int box) { return box == SXB_SEQ ? &C.sxqpg[s % 3] : box == SXB_MACS ? &C.sxmacpg[s % 3] : sxb_mod(s, box) >= 0 ? &C.sxmpg[s % 3][sxb_mod(s, box)] : &C.sxpg[s % 3][(box - 1) & 3]; }
int sxb_dv(int s, int box) { return box == SXB_SEQ ? DV_SSEQ0 + s : box == SXB_MACS ? DV_MACRO : sxb_mod(s, box) >= 0 ? DV_SMOD(s, sxb_mod(s, box)) : m_sx_dv(&P, s, box - 1); }
static const char *sx_name(int s) { return s == 0 ? "Return A" : s == 1 ? "Return B" : "Master"; }
static void sx_page_say(int s)                          /* "Return A. Delay, Equaliser, Mix" */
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

static void wheel_turn(int d)
{
    const int t = C.trk;
    int hs[16], nh, ht, hp, i;
    if (C.ov == OV_PAGES) {
        pl_turn(d);
        return;
    }
    C.toast_until = 0;                                  /* what the wheel shows now is not hidden behind the last thing's message, */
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
            if (C.ov == OV_LAYOUT)                      /* the pads are laid out so at once: seen and played before it is kept */
                param(C.trk, DV_PADS, PD_LAYOUT, (float)c_lay_at(C.ov_sel), -1);
            ov_say();
        }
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
        clip(FC_CLIP_SPAN, -1, clampi(c->len + d * (c_shift() ? 16 : 1), 1, (FD_NPAGE - c->la) * 16), -1, 0);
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
    if (held_sx() >= 0) {                               /* a strip's button held: a return's pan, as a track's (263); the master has none */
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
    if (ht >= 0 && C.mode == MODE_NOTE) {               /* a track button held: its pan */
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

static void wheel_press(void)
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
    if (c_mfx_front(t, MZ_RAKE)) {                      /* RAKE: stopped dead */
        rake_stop();
        return;
    }
    if (c_mfx_front(t, MZ_GRIII)) {                     /* GRIII: the chosen voice muted, or let play */
        gr_mute();
        return;
    }
    if (C.grab) {                                       /* Grab: onto the chosen pad, the sampler or the chosen clip */
        grab_go(T()->pad_sel & (FD_NPAD - 1));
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
    if (c_held_steps(0)) {                              /* a step held: the encoders go to TRIG, and back (7.2) */
        use_held();
        if (!C.trig_view) {
            C.trig_view = 1;
            say("Trig page");
        } else {
            C.trig_view = 0;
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

static void back_click(void)
{
    const int t = C.trk;
    if (C.ov == OV_BROWSE) { br_back(); return; }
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
        param(t, DV_PADS, PD_LAYOUT, (float)C.lay_was, -1);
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
    else if (C.cb_armed || C.cb_mark[0] | C.cb_mark[1] | C.cb_mark[2] | C.cb_mark[3] | C.cb_mark[4] | C.cb_mark[5] | C.cb_mark[6] | C.cb_mark[7])
        marks_clear();
    else if (C.mode == MODE_NOTE && C.indev[t]) C.indev[t] = 0;
    else return;
    say_view();
}

static void home(void)
{
    if (C.ov == OV_LAYOUT)
        param(C.trk, DV_PADS, PD_LAYOUT, (float)C.lay_was, -1);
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
static int lo_has(int lo, int c) { return lo >= FD_NT ? !m_clip_empty(&P.sclip[(lo - FD_NT) % 3][c & (FD_NC - 1)]) : c_clip_has(lo, c); }
static int lo_clip(int lo) { return lo >= FD_NT ? Q.sx[(lo - FD_NT) % 3].clip : Q.tr[lo].clip; }     /* the clip a lane owner plays, -1 none (310) */
/* the lane owner plays clip c and c holds something, or it is a track recording into c (Record on, the track armed: q_armed, the
 * engine's own answer). Every head sits on its chosen clip once the transport runs, an empty one too (a strip's from the start,
 * q_sx_home), and plays nothing there (BETA-18-REVIEW-3 U1, docs/M0-AUDIT.md 324); a track recording into an empty clip plays it (338) */
static int lo_plays(int lo, int c) { return c >= 0 && lo_clip(lo) == c && (lo_has(lo, c) || (lo < FD_NT && Q.rec && q_armed(lo))); }
static int lo_playing(int lo) { return lo_clip(lo) >= 0; }
static void clip_step(int d)                            /* Shift + Left/Right: the lane owner's clip before or after, a track's or a strip's (259) */
{
    const int t = c_lo(), was = c_lo_sel(t);
    int i;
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

static void arrows(int d)
{
    const int t = c_lo();                               /* (the lane owner's pages: a strip's by the track's code, 259) */
    int hs[16], nh = c_held_steps(hs), hp = held_page(), i;
    if (C.ov)
        return;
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

static void plus_minus(int d)
{
    const fd_track *t = T();
    int hs[16], nh = c_held_steps(hs), hp = held_page(), i;
    char num[16];
    if (C.ov && C.ov != OV_LAYOUT)                      /* (the pads are played while their layout is chosen: so are these) */
        return;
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

/* ------------------------------------------------------------------ the pads */
/* A kit in the LAYERS layout (docs/M0-AUDIT.md 82): the right sixteen pads are the chosen pad's eight layers, twice.
 * The lower two rows choose a layer (1 to 4, then 5 to 8), and play it alone while the transport is stopped; the upper
 * two play the whole pad at eight pitches, its own and seven semitones up, by hand only. A press on the first free
 * place makes a layer there and opens the list of what it can hold. Mute held with a pad that chooses mutes that layer;
 * Delete held with one takes it away. Every press is said. */
static void pop_layers(void) { C.pop = POP_LAYER, C.pop_until = C.now + 1800u; }
void c_pad_say(int t, int pad, char *out, int cap)       /* a pad and its layers, said */
{
    const fd_track *k = &P.t[t];
    const int n = m_lay_n(k, pad &= FD_NPAD - 1), mode = (int)(k->slot[pad].strip[PS_MODE] + 0.5f) % PM_N;
    static const char *const MODE[PM_N] = { "stack", "velocity", "cycle", "random", "morph", "sequence" };
    if (n < 2 && m_pad_empty(&k->slot[pad])) snprintf(out, (size_t)cap, "Pad %d, empty", pad + 1);
    else if (n < 2) snprintf(out, (size_t)cap, "%s", c_pad_name(t, pad));
    else snprintf(out, (size_t)cap, "%s. %d layers, %s", c_pad_name(t, pad), n, MODE[mode]);
}
static void lay_pad(int t, int pad, int vel)
{
    const fd_track *k = &P.t[t];
    const int p = k->pad_sel & (FD_NPAD - 1), row = pad / 8, i = (row & 1) * 4 + pad % 8 - 4, hear = row >= 2, n = m_lay_n(k, p);
    const int s = i < n ? m_lay_slot(k, p, i) : -1, full = s >= 0 && !m_pad_empty(&k->slot[s]);
    char a[12];
    snprintf(a, sizeof a, "LAYER %d", i + 1);
    if (hear) {                                         /* the upper two rows: the whole pad at eight pitches, its own and seven semitones up. Played by hand: not written */
        if (n < 2 && m_pad_empty(&k->slot[p])) {
            say("Pad %d is empty", p + 1);
            return;
        }
        C.padlay[pad] = (int8_t)(p + 1), C.padtrk[pad] = (uint8_t)t;
        cmd(FC_LAYER, t, -1, p, 10, i, (float)vel / 127.0f);
        if (i) say("%s, up %d", c_pad_name(t, p), i);
        else say("%s", c_pad_name(t, p));
        return;
    }
    pop_layers();
    if (s < 0) {                                        /* no layer there */
        if (i == n && n < FD_NLAY && !C.mute.down && !C.del.down) {     /* the first free one: a layer is made there, and the list of what it can hold opens */
            if (cmd(FC_LAYER, t, -1, p, 0, 0, 0)) {
                say("Layer %d added. Choose what it holds", i + 1);
                if (C.ov == OV_BROWSE)
                    br_target(m_cur_slot(k));
                else
                    ov_open(OV_SRC);
            }
        } else
            say("Layer %d: none. Layer %d comes first", i + 1, n + 1);
        return;
    }
    if (C.mute.down && !hear) {                         /* Mute and a pad that chooses: that layer muted, or let sound again */
        const int was = k->slot[s].lay[LA_MUTE] > 0.5f;
        C.mute.used = 1;
        if (cmd(FC_LAYER, t, -1, p, 3 + LA_MUTE, i, was ? 0.0f : 1.0f)) {
            msg(a, was ? "UNMUTED" : "MUTED");
            say("Layer %d, %s, %s", i + 1, c_slot_name(t, s), was ? "sounds again" : "muted");
        }
        return;
    }
    if (C.del.down && !hear) {                          /* Delete and a pad that chooses: that layer taken away */
        char nm[28];
        snprintf(nm, sizeof nm, "%s", c_slot_name(t, s));
        C.del.used = 1;
        if (cmd(FC_LAYER, t, -1, p, 1, i, 0)) {
            msg(a, n > 1 ? "TAKEN AWAY" : "EMPTIED");
            say(n > 1 ? "Layer %d, %s, taken away. %d left" : "Layer %d, %s, taken away. The pad is empty", i + 1, nm, n - 1);
            if (C.ov == OV_BROWSE)
                br_target(m_cur_slot(k));
        }
        return;
    }
    if (full && !Q.playing) {                           /* stopped: the layer chosen is heard too, by itself, whatever the pad's mode; let go with the pad */
        C.padlay[pad] = (int8_t)(p + 1), C.padtrk[pad] = (uint8_t)t;
        cmd(FC_LAYER, t, -1, p, 9, i, (float)vel / 127.0f);
    }
    if (k->lay_sel != i) {
        cmd(FC_LAYER, t, -1, p, 2, i, 0);
        if (C.ov == OV_BROWSE)
            br_target(m_cur_slot(k));
    }
    say("Layer %d, %s%s", i + 1, c_slot_name(t, s), k->slot[s].lay[LA_MUTE] > 0.5f ? ", muted" : "");
}
/* STRUM's chord as words: its name, the capo, then each string low to high, its fret or "not played" */
static void strum_say(int t)
{
    const fd_track *k = &P.t[t];
    const int chord = (int)lroundf(k->synth[ST_CHORD]), capo = (int)lroundf(k->synth[ST_CAPO]), n = st_strings((int)lroundf(k->synth[ST_TUNING]));
    char w[48], frets[96] = "";
    int8_t f[ST_NS];
    int s;
    st_chord_say(chord, w, sizeof w);
    st_shape(k->sblob, k->synth, chord, f);
    for (s = 0; s < n; s++) {
        char one[8];
        snprintf(one, sizeof one, "%d", f[s]);
        snprintf(frets + strlen(frets), sizeof frets - strlen(frets), "%s%s", s ? ", " : "", f[s] < 0 ? "not played" : f[s] == 0 ? "open" : one);
    }
    if (capo) say("%s, capo at %d. %s", w, capo, frets);
    else say("%s. %s", w, frets);
}
/* a chord pad: the strings fretted to it, as a value (a step's lock where steps are held, as a knob's is; with Record
 * on, a lock where the clip plays). It stays when the pad is let go. Its name shows large; it is not said while
 * playing (the wheel's touch says it). The capo pads move CAPO a fret */
static void strum_pad(int t, int pad)
{
    const int ch = c_strum_pad(t, pad);
    int hs[16], nh = c_held_steps(hs), i;
    if (ch == SPAD_UP || ch == SPAD_DOWN) {
        const int capo = clampi((int)lroundf(P.t[t].synth[ST_CAPO]) + (ch == SPAD_UP ? 1 : -1), 0, 12);
        char b[8];
        param(t, DV_SOUND, ST_CAPO, (float)capo, -1);
        snprintf(b, sizeof b, "%d", capo);
        toast("CAPO", capo ? b : "NONE");
        if (capo) say("Capo at fret %d", capo);
        else say("No capo");
        return;
    }
    {
        const int chord = ch == SPAD_OPEN ? 0 : ch;
        char w[48];
        st_chord_say(chord, w, sizeof w);
        if (nh) {                                       /* steps held: the chord on them */
            use_held();
            keep_once("STEP CHORD");
            for (i = 0; i < nh; i++)
                param(t, DV_SOUND, ST_CHORD, (float)chord, hs[i]);
            toast("STEP CHORD", ST_CHORD_NAME[chord]);
            say("Step %d, %s", hs[0] % 16 + 1, w);
            return;
        }
        param(t, DV_SOUND, ST_CHORD, (float)chord, -1);
        toast("CHORD", ST_CHORD_NAME[chord]);
        if (!Q.playing)
            say("%s", w);
    }
}
static void pad_down(int pad, int vel)
{
    const int t = C.trk;
    const fd_track *k = T();
    int pitch, hs[16], nh, i;
    C.pad_at = C.now ? C.now : 1;                       /* (a ZONES track's chosen zone follows what the hand plays: zones_tick) */
    if (C.ov == OV_NAME) {                              /* a name being written has the pads: each types its character */
        const char ch = c_name_key(pad, C.shift.down || C.shift_latch);
        if (ch)
            name_type(ch);
        return;
    }
    if (C.ov == OV_PAGES) {                             /* Capture held: the pads are the devices and their pages */
        pl_pad(pad);
        return;
    }
    if (c_sview() && !C.ov) {                           /* the returns and the master: the pads are dark and play nothing; in loop mode, the track's Loop pads on the strip's clip (255) */
        if (c_loop_mode()) {
            C.loop.used = 1;
            loop_pad(pad);
        }
        return;
    }
    if (C.ov && C.ov != OV_LAYOUT && !(((C.ov == OV_BROWSE || (C.ov == OV_LIB && C.lib_kit)) && k->type == TY_KIT && C.mode == MODE_NOTE) || (C.ov == OV_LIB && C.lib_kit == 2 && k->type == TY_SYNTH && C.mode == MODE_NOTE)))      /* (a kit's pads stay pads while its sounds are browsed, and while kits are, a synth's while its chains are (139); and any track's while their layout is chosen) */
        return;
    if (C.grab) {                                       /* Grab: the pad pressed takes the bars */
        grab_pad(pad);
        return;
    }
    if (C.mode == MODE_SESSION) {
        session_pad(pad, vel);
        return;
    }
    if (c_loop_mode()) {
        C.loop.used = 1;
        loop_pad(pad);
        return;
    }
    if (c_stut(t) >= 0) {                               /* STUTTER's page: a pad holds it (stut_pad) */
        stut_pad(t, c_stut(t), pad);
        return;
    }
    if (c_strum_pad(t, pad) != -1) {                    /* STRUM's chords and capo (docs/DEVICES-PLAN.md 5.4) */
        strum_pad(t, pad);
        return;
    }
    pitch = c_pad_pitch(t, pad);
    if (pitch < 0)
        return;
    vel = pf_vel(vel);                                  /* as hard as the settings make it (Shift + Step 10) */
    if (k->type == TY_KIT && C.mute.down && !C.ov && (pad % 8 < 4 || m_kit_both(k))) {
        C.mute.used = 1;
        pad_mute(t, (pitch - 36) & (FD_NPAD - 1), c_shift());
        return;
    }
    if (m_kit_lays(k) && pad % 8 >= 4) {                /* the chosen pad's layers, and the pad at eight pitches */
        lay_pad(t, pad, vel);
        return;
    }
    if (m_kit_pitch(k) && pad % 8 >= 4) {               /* the chosen pad at sixteen pitches, a semitone a pad upward from the lowest. By hand: nothing writes it */
        const int p = k->pad_sel & (FD_NPAD - 1), off = (pad / 8) * 4 + pad % 8 - 4 + C.pbase[t];
        if (m_lay_n(k, p) < 2 && m_pad_empty(&k->slot[p])) {
            say("Pad %d is empty", p + 1);
            return;
        }
        C.padlay[pad] = (int8_t)(p + 1), C.padtrk[pad] = (uint8_t)t;
        nh = c_held_steps(hs);
        if (nh) {                                       /* a step held: the pad is on it, at this pitch (docs/M0-AUDIT.md 92) */
            const fd_clip *c = c_clip();
            use_held();
            keep_once("STEP PITCH");
            for (i = 0; i < nh; i++) {
                int idx[FD_CHORD], n = m_step_notes(c, hs[i], idx), j, found = 0;
                for (j = 0; j < n; j++)
                    found |= c->n[idx[j]].pitch == 36 + p;
                if (!found)
                    clip(FC_NOTE_PUT, hs[i], 36 + p, C.lastv[t][0] && C.last[t][0] == 36 + p ? C.lastv[t][0] : 100, 0), grow(hs[i]);
                step_semis(hs[i], p, off);
            }
            if (!Q.playing)
                cmd(FC_LAYER, t, -1, p, 10, off, (float)vel / 127.0f);
            if (off) say("Step %d, %s, %s %d", hs[0] % 16 + 1, c_pad_name(t, p), off > 0 ? "up" : "down", off > 0 ? off : -off);
            else say("Step %d, %s, at its pitch", hs[0] % 16 + 1, c_pad_name(t, p));
            C.last[t][0] = (uint8_t)(36 + p), C.nlast[t] = 1, C.lastsemi[t] = (int8_t)off;
            return;
        }
        cmd(FC_LAYER, t, -1, p, 10, off, (float)vel / 127.0f);
        if (C.last[t][0] != 36 + p || C.nlast[t] != 1 || !C.lastv[t][0])
            C.lastv[t][0] = 100;
        C.last[t][0] = (uint8_t)(36 + p), C.nlast[t] = 1, C.lastsemi[t] = (int8_t)off;      /* a step put in next is this pad at this pitch */
        if (off) say("%s, %s %d", c_pad_name(t, p), off > 0 ? "up" : "down", off > 0 ? off : -off);
        else say("%s", c_pad_name(t, p));
        return;
    }
    if (k->type == TY_KIT) {
        if (pad % 8 < 4 || m_kit_both(k)) {
            const int other = k->pad_sel != pitch - 36;         /* (another pad than the chosen one: its name is said below as it is chosen) */
            if (k->pad_sel != pitch - 36) {
                char w[64];
                cmd(FC_PAD_SELECT, t, -1, pitch - 36, 0, 0, 0);
                c_pad_say(t, k->pad_sel, w, sizeof w);
                say("%s", w);
                if (m_kit_lays(k))
                    pop_layers();
                if (C.ov == OV_BROWSE)
                    br_target(m_cur_slot(k));
            }
            if (c_shift() && !C.del.down) {             /* Shift + a pad: chosen, and not sounded (the owner, docs/M0-AUDIT.md 88) */
                C.shift.used = 1;
                if (!other) {
                    char w[64];
                    c_pad_say(t, k->pad_sel, w, sizeof w);
                    say("%s", w);
                }
                return;
            }
        } else
            vel = ((pad / 8) * 4 + pad % 8 - 4 + 1) * 8 - 1;    /* the right 16: 16 velocities of the selected pad */
    }
    if (C.del.down && c_tumbling(t)) {                  /* Delete + a pad under TUMBLE: that pitch's notes out of the polygon */
        const fd_clip *c = c_clip();
        int gone = 0;
        keep("TAKE NOTE OUT");
        for (i = c->tn - 1; i >= 0; i--)
            if (c->tp[i] == pitch)
                gone += clip(FC_TUMBLE, 1, i, 0, 0);
        if (gone) msg("NOTE", "TAKEN OUT");
        else msg("NOT IN", "THE POLYGON");
        return;
    }
    if (C.del.down) {                                   /* Delete + a pad: that note out of the whole clip */
        keep("DELETE NOTE");
        clip(FC_NOTE_DEL, -1, pitch, 0, 0);
        msg("NOTE", "DELETED");
        return;
    }
    C.padpitch[pad] = (int8_t)pitch, C.padtrk[pad] = (uint8_t)t;
    cmd(FC_PAD, t, -1, pitch, vel, 0, 0);
    if (c_tumbling(t)) {                                /* under TUMBLE a pad played is a note dropped into the polygon: it holds twelve */
        char nm[8];
        m_note_name(pitch, nm);
        keep("DROP NOTE");
        if (cmdq(FC_TUMBLE, t, T()->clip_sel, -1, 0, pitch, 0, 0, 0, 0)) {
            g_keep = 0;
            if (Q.tr[t].clip < 0 && Q.tr[t].queued < 0)        /* into a stopped track: its clip plays, as a step put in does */
                cmd(FC_LAUNCH, t, T()->clip_sel, 2, 0, 0, 0);
            say("%s dropped in, %d of 12", nm, c_clip()->tn);
        } else {
            g_keep = 0;
            msg("THE POLYGON", "IS FULL");
        }
        return;
    }
    nh = c_held_steps(hs);
    if (nh) {                                           /* a step held: the note goes in, or comes out */
        const fd_clip *c = c_clip();
        const int velpad = k->type == TY_KIT && pad % 8 >= 4 && !m_kit_both(k);
        if (velpad)
            say("Step %d, %s, velocity %d", hs[0] % 16 + 1, c_pad_name(t, (pitch - 36) & (FD_NPAD - 1)), vel);
        use_held();
        keep_once("STEP NOTES");
        for (i = 0; i < nh; i++) {
            int idx[FD_CHORD], n = m_step_notes(c, hs[i], idx), j, found = -1;
            for (j = 0; j < n; j++)
                if (c->n[idx[j]].pitch == pitch)
                    found = idx[j];
            if (velpad) {                               /* one of a kit's sixteen strengths: the pad is on the step, that hard */
                clip(FC_NOTE_PUT, hs[i], pitch, vel, 0);
                if (found < 0)
                    grow(hs[i]);
            } else if (found >= 0)
                clip(FC_NOTE_DEL, hs[i], pitch, 0, 0);
            else {
                const uint8_t pp = (uint8_t)pitch, pv = (uint8_t)vel;
                step_fill(hs[i], &pp, &pv, 1);
            }
        }
        set_last(c, hs[0]);
        return;
    }
    /* the last notes: a chord is the pads down together */
    {
        int others = 0;
        for (i = 0; i < 32; i++)
            others += i != pad && C.padpitch[i] >= 0 && C.padtrk[i] == t;
        if (!others)
            C.nlast[t] = 0;
        if (k->type == TY_KIT && (pad % 8 < 4 || m_kit_both(k)))      /* the pad itself struck: at its own pitch again */
            C.lastsemi[t] = 0;
        if (C.nlast[t] < FD_CHORD)
            C.last[t][C.nlast[t]] = (uint8_t)pitch, C.lastv[t][C.nlast[t]] = (uint8_t)vel, C.nlast[t]++;
    }
}

/* A pad's pressure is the hand's pressure on the track that pad plays: the most of the pads held there. It is what an
 * instrument hears as pressure (JUNE's MOD LFO, docs/DEVICES-PLAN.md 5.1; the hand map's PRESSURE) */
static uint8_t g_press[32];
static void pad_press(int pad, int v)
{
    static int was[FD_NT];
    int t, k, top = 0;
    if (pad < 0 || pad >= 32 || C.padpitch[pad] < 0)
        return;
    t = C.padtrk[pad] & (FD_NT - 1);
    g_press[pad] = (uint8_t)(v & 127);
    for (k = 0; k < 32; k++)
        if (C.padpitch[k] >= 0 && (C.padtrk[k] & (FD_NT - 1)) == t && g_press[k] > top)
            top = g_press[k];
    {                                                   /* (a pad sends its pressure many times a second: a change that small is not sent. Others
                                                         * set the track's pressure too, a keyboard's or a recording's: what it is now is asked) */
        const int now = (int)(md_expr(t, XS_PRESS) * 127.0f + 0.5f);
        if ((top == was[t] || (top && abs(top - was[t]) < 2)) && abs(top - now) < 2 && (top || !now))
            return;
    }
    was[t] = top;
    cmd(FC_EXPR, t, -1, XS_PRESS, 0, 0, (float)top / 127.0f);
}
static void pad_up(int pad)
{
    session_pad_up(pad);
    if (stut_pad_up(pad))
        return;
    if (C.padpitch[pad] >= 0 && g_press[pad])
        pad_press(pad, 0);
    if (C.padlay[pad]) {                                /* a layer played alone is let go */
        cmd(FC_LAYER, C.padtrk[pad], -1, C.padlay[pad] - 1, 9, 0, 0);
        C.padlay[pad] = 0;
    }
    if (C.padpitch[pad] >= 0) {
        cmd(FC_PAD, C.padtrk[pad], -1, C.padpitch[pad], 0, 0, 0);
        C.padpitch[pad] = -1;
    }
}

/* ------------------------------------------------------------------ buttons */
static int rec_takes(int t) { return P.t[t].type != TY_AUDIO && !c_tumbling(t); }       /* a track whose clips take notes played */
static void press(btn *b) { b->down = 1, b->held = 0, b->used = 0, b->t = C.now; }

static void track_btn(int row, int down)
{
    btn *b = &C.trkb[row];
    const int t = C.bank * 4 + row;
    if (C.ov)
        return;
    if (c_sview()) {                                    /* the returns and the master: the first three buttons, the fourth dark (34 D) */
        if (down && row < 3 && C.mute.down) {           /* Mute + its button: a return muted or heard again, as a track is (263); the one state the mixer sets */
            C.mute.used = 1;
            if (row == 2) {
                toast("NO MUTE", "ON THE MASTER");
                say("NO MUTE ON THE MASTER. It is what is heard");
            } else if (cmd(FC_STRIP_FX, -1, -1, row, 4, 0, (P.rmute >> row & 1) ? 0.0f : 1.0f))
                say("%s %s", sx_name(row), (P.rmute >> row & 1) ? "muted" : "unmuted");
            return;
        }
        if (down && row < 3 && C.copy.down) {           /* Copy + a return's button: copied; Copy + the other's: put there, as a track's (276) */
            C.copy.used = 1;
            if (row == 2) {
                toast("NOT DONE", "");
                say("A return is copied over the other return only");
            } else if (!C.tcb || C.tcb == FD_NT + row + 1) {
                C.tcb = FD_NT + row + 1, cb_unarm();
                toast(row ? "RETURN B" : "RETURN A", "COPIED");
                say("%s copied. Keep Copy held and press the other return's button to put it there", sx_name(row));
            } else if (cmd(FC_TRACK_COPY, FD_NT + row, -1, C.tcb - 1, 0, 0, 0)) {
                C.sxsel[row] = (uint8_t)c_sx_box_at(row, c_sx_first(row));
                toast("COPIED TO", row ? "RETURN B" : "RETURN A");
                say("%s copied to %s. Undo brings back what %s held", sx_name((C.tcb - 1 - FD_NT) % 3), sx_name(row), sx_name(row));
            }
            return;
        }
        if (down && row < 3) {
            C.strk = row; if (!C.sxin[row]) C.sxin[row] = 1, C.sxsel[row] = (uint8_t)c_sx_box_at(row, c_sx_first(row));     /* (first in, on its first box: MIX is last, 241) */
            sx_page_say(row);
            press(b);                                   /* (held: the wheel its pan, Volume its level, as a track's button held: 263) */
        } else if (!down)
            b->down = b->held = b->used = 0;
        return;
    }
    if (C.mode == MODE_SESSION) {
        if (down)
            session_track_btn(row);
        return;
    }
    if (down) {
        if (c_shift()) {                                /* Shift + track: the same row in the other bank */
            C.bank ^= 1;
            track_select(C.bank * 4 + row);
            return;
        }
        if (C.mute.down) {
            track_mute(t, C.shift.down);
            return;
        }
        if (C.copy.down) {                              /* Copy + a track's button: that track copied; Copy + another's: put there (docs/M0-AUDIT.md 99) */
            char a[12];
            C.copy.used = 1;
            snprintf(a, sizeof a, "TRACK %d", t + 1);
            if (!C.tcb || C.tcb == t + 1) {
                C.tcb = t + 1, cb_unarm();
                toast(a, "COPIED");
                say("Track %d copied. Keep Copy held and press another track's button to put it there", t + 1);
            } else if (cmd(FC_TRACK_COPY, t, -1, C.tcb - 1, 0, 0, 0)) {
                C.indev[t] = 0, C.nlast[t] = 0, C.spage[t] = 0, C.dev[t] = DV_SOUND;
                memset(C.page[t], 0, sizeof C.page[t]);
                toast("COPIED TO", a);
                say("Track %d copied to track %d. Undo brings back what track %d held", C.tcb, t + 1, t + 1);
            }
            return;
        }
        if (C.del.down)
            return;
        press(b);
        return;
    }
    if (b->down && !b->used && !b->held && t != C.trk)
        track_select(t);
    else if (b->down && !b->used && !b->held)
        say_view();
    b->down = b->held = b->used = 0;
}

static void capture_now(void)                          /* what was just played, into the chosen clip */
{
    keep("CAPTURE");
    if (cmdq(FC_CAPTURE, C.trk, T()->clip_sel, -1, 0, 0, 0, 0, 0, 0)) {
        char b[16];
        snprintf(b, sizeof b, "%d NOTE%s", (int)R.result, R.result == 1 ? "" : "S");
        toast("CAPTURED", b);
        say("Captured %d note%s into clip %d", (int)R.result, R.result == 1 ? "" : "s", T()->clip_sel + 1);
        if (C.spage[C.trk] >= c_clip()->pages)
            C.spage[C.trk] = c_clip()->la;
    } else if (R.code == FD_E_NOTHING_CAPTURED) {
        toast("NOTHING", "PLAYED YET");
        say("Nothing was played to capture");
    } else
        refused();
    g_keep = 0;
}
static void on_cc(int cc, int v)
{
    const int down = v > 0;
    const int rel = v < 64 ? v : v - 128;
    if (cc != CC_MODE && C.toggle.down)
        C.toggle.used = 1;
    if (cc != CC_SHIFT && C.shift.down)
        C.shift.used = 1;
    if (cc >= CC_KNOB1 && cc < CC_KNOB1 + 8) { enc_turn(cc - CC_KNOB1, rel); return; }
    if (cc == CC_VOLUME) { volume_turn(rel); return; }
    if (cc == CC_JOG) { wheel_turn(rel); return; }
    if (cc >= CC_TRACK4 && cc <= CC_TRACK1) { track_btn(CC_TRACK1 - cc, down); return; }
    switch (cc) {
    case CC_JOG_CLICK:
        if (down)
            wheel_press();
        break;
    case CC_SHIFT:
        if (down) {
            if (C.shift_latch) {
                C.shift_latch = 0, C.shift.down = 1, C.shift.used = 1;
                say("Shift off");
            } else
                press(&C.shift);
        } else {
            if (C.shift.down && !C.shift.used && !C.shift.held) {
                if (C.now - C.shift_up < FD_DOUBLE_MS + FD_HOLD_MS) {   /* a double click: latched */
                    C.shift_latch = 1;
                    say("Shift latched");
                }
                C.shift_up = C.now;
            }
            C.shift.down = 0;
        }
        break;
    case CC_MODE:
        if (down)
            press(&C.toggle);
        else {
            if (C.toggle.down && !C.toggle.used && !C.toggle.held && !C.sampling && !C.ov
                && ((C.mode == MODE_NOTE && C.mixer) || C.mode == MODE_SESSION) && C.spg >= SP_TRACK && C.spg <= SP_SB) {
                /* a mixer up: the tracks, or the returns and the master (the owner, docs/mockups/move-screen 34 C) */
                C.mixbank = !C.mixbank;
                say(C.mixbank ? "Returns and master" : "Tracks");
            } else if (C.toggle.down && !C.toggle.held && (C.shift.down || C.shift_latch) && !(C.mode == MODE_NOTE && C.mixer)) {
                /* Shift + a click, outside a mixer: the returns and the master in place of the tracks, and again back (the owner, 34 D) */
                view_reset();                           /* (a step held, a list, Sampling Mode: none of them crosses to the other side; 284) */
                C.sview = !C.sview;                     /* (in Session Mode it stays there: their clips on the first three columns, 34 E) */
                if (C.mode == MODE_SESSION)
                    C.spg = SP_CLIP;
                if (C.sview) {
                    if (!C.sxin[C.strk]) C.sxin[C.strk] = 1, C.sxsel[C.strk] = (uint8_t)c_sx_box_at(C.strk, c_sx_first(C.strk));     /* (on its first effect: 243) */
                    sx_page_say(C.strk);
                } else
                    say_view();
            } else if (C.toggle.down && !C.toggle.used && !C.toggle.held) {    /* a quick click: the mode, at its release */
                C.mixbank = 0;
                view_reset();
                C.mode = C.mode == MODE_NOTE ? MODE_SESSION : MODE_NOTE;
                C.mixer = 0, C.mix_from = 0;            /* (a mixer left by the mode's click forgets where it was opened from, as Back's closing does: G, 381) */
                say_view();
            }
            C.toggle.down = 0;
        }
        break;
    case CC_BACK:
        if (down)
            press(&C.back);
        else {
            if (C.back.down && !C.back.used && !C.back.held)
                back_click();
            C.back.down = 0;
        }
        break;
    case CC_PLAY:
        if (!down)
            break;
        if (C.del.down) {                               /* Delete held + Play: the selected clip cleared */
            keep("CLEAR CLIP");
            clip(FC_CLIP_OP, 3, 0, 0, 0);               /* emptied, and still the track's clip (the lane owner's: a strip's, 259) */
            C.spage[c_lo()] = 0;
            msg("CLIP", "CLEARED");
        } else if (C.shift.down || C.shift_latch || C.toggle.down) {
            cmd(FC_PLAY, -1, -1, 2, 0, 0, 0);
            say("Retrigger");
        } else {
            /* Note Mode: the track in hand is heard, even if its clip was stopped in Session Mode */
            /* .. and with record on, an empty clip too: it is about to be played into (docs/M0-AUDIT.md 51) */
            if (c_lo() >= FD_NT) {                      /* .. among the returns, the chosen one's clip, not the track's behind (34 E; 259) */
                const int s2 = c_lo() - FD_NT;
                if (!Q.playing && !c_ssview() && Q.sx[s2].clip < 0 && (!m_clip_empty(c_clip()) || Q.rec))     /* (as a track's: and with record on, an empty one; in Session Mode nothing launched, as a track's: 289) */
                    cmd(FC_LAUNCH, FD_NT + s2, P.ssel[s2], 2, 0, 0, 0);     /* (the track's, on its address: 275) */
            } else if (!Q.playing && C.mode == MODE_NOTE && Q.tr[C.trk].clip < 0 && (c_clip_has(C.trk, T()->clip_sel) || (Q.rec && rec_takes(C.trk))))
                cmd(FC_LAUNCH, C.trk, T()->clip_sel, 2, 0, 0, 0);
            if (q_counting()) {                         /* Play while it counts in: nothing starts */
                cmd(FC_PLAY, -1, -1, 0, 0, 0, 0);
                say("Stopped");
                break;
            }
            cmd(FC_PLAY, -1, -1, !Q.playing, 0, 0, 0);
            if (q_counting()) say("Count in, %d bar%s", C.set_count, C.set_count == 1 ? "" : "s");
            else say(Q.playing ? "Playing" : "Stopped");
        }
        break;
    case CC_REC:
        if (down) {
            cmd(FC_RECORD, -1, -1, !Q.rec, 0, 0, 0);
            /* Record on while the clock runs and the track in hand plays nothing: its chosen clip starts at the bar, to
             * be played into. Before this there was no way to record into an empty clip (docs/M0-AUDIT.md 51) */
            if (c_lo() >= FD_NT) {                      /* among the returns: the strip's clip, to be recorded into, never the track's behind (259) */
                const int s2 = c_lo() - FD_NT;
                if (Q.rec && Q.playing && !c_ssview() && Q.sx[s2].clip < 0 && Q.sx[s2].queued < 0) {     /* (in Session Mode nothing launched, as a track's: 289) */
                    cmd(FC_LAUNCH, FD_NT + s2, P.ssel[s2], 0, 0, 0, 0);     /* (the track's, on its address: 275) */
                    say("Record on. Clip %d from the next bar", P.ssel[s2] + 1);
                } else
                    say(Q.rec ? "Record on" : "Record off");
            } else if (Q.rec && Q.playing && C.mode == MODE_NOTE && Q.tr[C.trk].clip < 0 && Q.tr[C.trk].queued < 0 && rec_takes(C.trk)) {
                cmd(FC_LAUNCH, C.trk, T()->clip_sel, 0, 0, 0, 0);
                say("Record on. Clip %d from the next bar", T()->clip_sel + 1);
            } else
                say(Q.rec ? "Record on" : "Record off");
        }
        break;
    case CC_UNDO:
        if (down) {
            const char *const w = cmdq(FC_UNDO, -1, -1, -1, c_shift() != 0, 0, 0, 0, 0, 0) && R.result ? u_was_what : 0;
            if (w) msg(c_shift() ? "REDO" : "UNDO", w);
            else msg("NOTHING", c_shift() ? "TO REDO" : "TO UNDO");
        }
        break;
    case CC_LOOP:
        if (C.mode == MODE_SESSION && !C.ov) {          /* a quick click: the stop mode, on until the next or until Session Mode is left (docs/mockups/move-screen 20) */
            if (down) {
                if (!c_shift())
                    press(&C.loop);
            } else {
                if (C.loop.down && !C.loop.used && C.now - C.loop.t < FD_HOLD_MS) {
                    C.stopm = !C.stopm;
                    toast("STOP MODE", C.stopm ? "ON" : "OFF");
                    say(C.stopm ? "Stop mode on" : "Stop mode off");
                }
                C.loop.down = 0;
            }
            break;
        }
        if (C.mode != MODE_NOTE || C.ov)
            break;
        if (down) {
            if (C.back.down) {
                C.back.used = 1;
                loop_trim();
            } else if (C.shift.down || C.shift_latch || C.toggle.down) {    /* Shift + Loop, held: Fill */
                cmd(FC_FILL, -1, -1, 1, 0, 0, 0);
                C.loop.down = 1, C.loop.used = 1;
                say("Fill");
            } else {
                press(&C.loop);
                memset(C.step, 0, sizeof C.step);
            }
        } else {
            if (Q.fill)
                cmd(FC_FILL, -1, -1, 0, 0, 0, 0);
            else if (C.loop.down && !C.loop.used && !C.loop.held) {
                C.loop_latch = !C.loop_latch;
                if (C.loop_latch) loop_pop();
                else say("Loop off");
            }
            C.loop.down = 0;
            if (!C.loop_latch)
                memset(C.step, 0, sizeof C.step);
        }
        break;
    case CC_MUTE:
        if (down) {
            int hs[16], nh = c_held_steps(hs), i;
            press(&C.mute);
            if (nh) {                                   /* a step held: muted, keeping what is on it */
                const fd_clip *c = c_clip();
                use_held();
                keep_once("MUTE STEP");
                for (i = 0; i < nh; i++)
                    clip(FC_TRIG_SET, hs[i], 6, !(c->t[hs[i]].flags & TF_MUTE), 0);
                say(c->t[hs[0]].flags & TF_MUTE ? "Step %d muted" : "Step %d unmuted", hs[0] % 16 + 1);
            } else
                say("Mute");
        } else
            C.mute.down = 0;
        break;
    case CC_COPY:
        if (down) {
            press(&C.copy);
            C.cb_hold = 0;
            say("Copy");
        } else {
            if (C.cb_hold && (C.mode == MODE_NOTE || c_sx_strip() >= 0))     /* (a return's page in Session Mode shows its clip's steps too: BETA-18-REVIEW C13, 303) */
                C.cb_armed = 1;
            C.copy.down = 0, C.cb_hold = 0, C.tcb = 0, C.scb = 0;
        }
        break;
    case CC_CAPTURE:                                    /* a name being written: kept. Else what was just played, into the chosen clip; with Shift, forgotten (docs/M0-AUDIT.md 99) */
        if (down && C.ov == OV_NAME)
            name_done();
        else if (down && C.ov == OV_PAGES && C.pl_pin)  /* the list pinned: closed, and nothing captured */
            pl_close();
        else if (down && !C.ov && c_shift()) {
            cmd(FC_CAPTURE, C.trk, T()->clip_sel, 1, 0, 0, 0);
            toast("CAPTURE", "CLEARED");
            say("What was played is forgotten");
        } else if (down && !C.ov) {
            /* In Note Mode a hold is the page list, so the click captures as it is let go; anywhere else, as it is pressed. A
             * kit's list is the chosen pad's pages (docs/mockups/move-screen 27) */
            if (!C.sampling && !C.grab) press(&C.capb);     /* (and in Session Mode and the mixer, the mixer's pages: 29) */
            else capture_now();
        } else if (!down && C.capb.down) {
            const int click = !C.capb.held && !C.capb.used && C.now - C.capb.t < FD_HOLD_MS;
            C.capb.down = 0;
            if (click && !C.ov && c_sview()) {          /* the returns and the master keep no notes (34 E) */
                toast("NOTHING", "TO CAPTURE");
                say("Nothing to capture here: the returns and the master keep no notes");
            } else if (click && !C.ov) capture_now();
            else if (C.ov == OV_PAGES && !C.pl_pin) pl_go();
        }
        break;
    case CC_DELETE:
        if (down && C.ov == OV_NAME) {
            name_delete();
            break;
        }
        if (down) {
            press(&C.del);
            C.cb_cut = 0;
            say("Delete");
        } else
            C.del.down = 0, C.cb_cut = 0;
        break;
    case CC_SAMPLE:
        if (!down)
            break;
        if (c_lo() >= FD_NT && !C.grab && !C.sampling)  /* among the returns: no pads or sampler to sample into, nothing to grab onto (260) */
            lo_refuse(c_shift() ? "NO GRAB" : "NO SAMPLING", "It has no pads to put a sound on");
        else if (c_shift())                             /* Shift + Sampling is Grab (10) */
            grab_toggle();
        else if (C.grab)
            grab_leave();
        else
            sampling_toggle();
        break;
    case CC_PLUS: if (down) plus_minus(1); break;
    case CC_MINUS: if (down) plus_minus(-1); break;
    case CC_LEFT: if (down && C.ov == OV_NAME) name_side(-1); else if (down) arrows(-1); break;
    case CC_RIGHT: if (down && C.ov == OV_NAME) name_side(1); else if (down) arrows(1); break;
    default: break;
    }
}

static void on_note(int n, int vel)
{
    if (C.toggle.down)
        C.toggle.used = 1;
    if (C.shift.down)
        C.shift.used = 1;
    if (n >= N_PAD0 && n < N_PAD0 + 32) {
        if (C.sampling && !C.ov) {
            if (vel) sampling_pad(n - N_PAD0);
            else sampling_pad_up(n - N_PAD0), pad_up(n - N_PAD0);   /* (and a pad that was held as Sampling came on is let go as any pad is: its note ends) */
        } else if (vel && c_fad()) fad_down(n - N_PAD0);
        else if (vel) pad_down(n - N_PAD0, vel);
        else if (!fad_up(n - N_PAD0)) pad_up(n - N_PAD0);
        return;
    }
    if (n >= N_STEP0 && n < N_STEP0 + 16) {
        const int i = n - N_STEP0;
        if (!vel && mix_step_up(i))
            return;
        if (C.sampling && !C.ov)                        /* the steps have no job there */
            return;
        if (!vel && C.arp_down >> i & 1) {              /* an arp step let go, wherever the Move is now */
            C.arp_down &= (uint16_t)~(1u << i), C.arp_began = 0;
            return;
        }
        if (!vel && i < 8 && C.cr_down >> i & 1) {      /* a chord key let go: on the CHORALROOT it was pressed on, if that is still there */
            if (C.cr_sl < FD_NMFX && P.t[C.cr_t].mfx[C.cr_sl] == MZ_CROOT)
                cr_key(C.cr_t, C.cr_sl, i, 0);
            else
                C.cr_down &= (uint8_t)~(1u << i);
            return;
        }
        if (vel && c_shift()) { shift_step(i); return; }
        if (c_qt_rec(C.trk)) {                          /* QUARTET recording: steps 14 to 16 REST, TIE, RATCHET; the others do nothing */
            if (vel && i >= 13)
                C.arp_down |= (uint16_t)(1u << i), C.arp_began = 0, qt_rec_key(C.trk, i - 12);
            return;
        }
        if (c_ev_own(C.trk) >= 0) {                     /* EVIL GENIUS's OWN: the step held, for the wheel and knobs 1 and 2 */
            if (vel)
                C.arp_down |= (uint16_t)(1u << i), C.arp_began = 0, ev_own_say(C.trk, c_ev_own(C.trk), i);
            return;
        }
        if (!C.ov && c_arp_front(C.trk)) {             /* an ARP's front: the step held, for the wheel and knob 1 */
            if (vel)
                C.arp_down |= (uint16_t)(1u << i), C.arp_began = 0, arp_say_step(i);
            return;
        }
        if (!C.ov && c_mfx_front(C.trk, MZ_CROOT)) {   /* CHORALROOT's front: steps 1 to 8 its chord keys; the rest have no job */
            if (vel && i < 8)
                cr_key(C.trk, DV_MFX_SLOT(C.dev[C.trk]), i, 1);
            return;
        }
        if (!C.ov && c_mfx_front(C.trk, MZ_GRIII)) {   /* GRIII's front: its steps are shown, not edited (its voice's numbers are the page's) */
            if (vel)
                gr_say(C.trk, DV_MFX_SLOT(C.dev[C.trk]));
            return;
        }
        if (C.ov) {                                     /* a list open: a step's press does nothing there; its release marks it let go, with no click, no
                                                         * toggle and no lock, so a step let go while a list was open is not held after it (the sixth
                                                         * review's reader, docs/M0-AUDIT.md 412) */
            if (!vel)
                C.step[i].down = C.step[i].held = C.step[i].used = 0, g_pg_dn[i] = 0;     /* (a clip's step, a page in loop mode, a strip's
                                                         * step: C.step; PULSE GATE's own pattern press: g_pg_dn. 414) */
            return;
        }
        if (c_lo() >= FD_NT && !c_loop_mode() && !c_ssview()) {     /* the returns and the master (34 E), among the returns or on a strip's mixer page (236): the track's own step code on the strip's clip (256; in Session Mode among the returns they are the columns' buttons, 289) */
            if (vel) note_step_down(i);
            else note_step_up(i);
            return;
        }
        if (c_pgate(C.trk) >= 0) {                      /* PULSE GATE's page: the steps are its PATTERN */
            if (vel) pg_step_down(i);
            else pg_step_up(i);
            return;
        }
        if (c_mix_steps() && vel)
            mix_step_down(i);
        else if (C.mode == MODE_SESSION)
            C.step[i].down = 0;
        else if (c_loop_mode()) {
            if (vel) loop_step_down(i);
            else loop_step_up(i);
        } else {
            if (vel) note_step_down(i);
            else note_step_up(i);
        }
        return;
    }
    if (n <= N_JOG_TOUCH) {                             /* a touch: it shows what it is at once */
        C.touch[n] = vel > 0;
        if (n == N_JOG_TOUCH && vel)                    /* the wheel touched inside SCOPE: its header, for a moment */
            C.schead_until = C.now + 1500u;
        if (n < 8 && !vel && Q.rec)                     /* a knob let go while Record is on: what it was turning stands where it stood (docs/M0-AUDIT.md 110) */
            cmdq(FC_LOCK_REC_END, -1, -1, -1, 0, 0, 0, 0, 0, 0);
        if (C.ov == OV_NAME && n == 0 && !C.nm_edit)    /* knob 1 touched: its letters under the name; let go, they go */
            C.nm_strip = vel > 0 && !C.nm_ok;
        if (n < 8 && vel && (C.mode == MODE_SESSION || C.mixer) && C.spg == SP_CLIP) {
            if (c_ssview()) {                           /* among the returns: knobs 1 to 3 choose return A, B, the master, as their buttons do; the rest nothing (289) */
                if (n < 3 && n != C.strk) {
                    C.strk = n; if (!C.sxin[n]) C.sxin[n] = 1, C.sxsel[n] = (uint8_t)c_sx_box_at(n, c_sx_first(n));
                    sx_page_say(n);
                }
            } else if (C.mode == MODE_SESSION && n < FD_NT && n != C.trk)   /* CLIP: a knob touched selects its track */
                track_select(n);
        } else if (n < 8 && vel && c_map_here() && !C.ov && !c_held_steps(0)) {
            float amt;                                  /* the mapping view: how far the knob's value follows the source; with Delete, no further */
            fd_target g;
            if (C.del.down)
                map_drop(n);
            else if (c_target(n, &g) && c_map_amount(n, &amt)) {
                char b[24];
                map_src_name(C.mapv - 1, C.map_src[C.mapv - 1], b, sizeof b);
                if (amt == 0) say("%s does not follow %s", g.p->name, b);
                else say("%s follows %s by %d percent", g.p->name, b, (int)lroundf(amt * 100.0f));
            } else if (c_target(n, &g))
                say("%s cannot follow a source", g.p->name);
        } else if (n < 8 && vel && e8_here(&(int){ 0 }, &(int){ 0 }) && !c_target(n, &(fd_target){ 0 })) {    /* EQ 8's band page: the knob's card and words (a value a macro holds has the card any value has) */
            int et, es;
            e8_here(&et, &es);
            e8_card(et, es, n);
        } else if (n < 8 && vel) {
            fd_target g;
            if (c_target(n, &g)) {
                char num[16], unit[8], sp[64];
                if (!C.tset && (C.mode == MODE_SESSION || C.mixer) && C.spg >= SP_LEVEL && C.spg <= SP_SB)      /* a knob a track: touched, it chooses its own */
                    DV_SMIX_S(g.dv) >= 0 ? (void)(C.strk = DV_SMIX_S(g.dv)) : mix_choose(g.track);
                C.pop = POP_ENC, C.pop_enc = n, C.pop_until = C.now + 1000u, C.pop_value_at = C.now + 600u;
                const char *why = 0;
                par_text(g.p, c_target_get(&g), num, unit, sp);
                if (c_ev_range(&g, c_target_get(&g), num, sp))
                    unit[0] = 0;
                c_tone_pair(&g, num, sp);
                c_route_text(&g, num, sp);
                if (g.dv == DV_ZONE && !P.t[g.track].nzone)     /* (no zone to have a value: its name alone, and why) */
                    snprintf(sp, sizeof sp, "%s", g.p->name);
                if (DV_SMIX_S(g.dv) >= 0) {             /* a strip's MIX: "Return A level, 70 percent" (227) */
                    const char *c = strstr(sp, ": ");
                    char v2[40], lab[16];
                    int a2, n2 = 0;
                    for (c = c ? c + 2 : sp, a2 = 0; c[a2] && n2 < (int)sizeof v2 - 10; a2++)
                        if (c[a2] == '%') n2 += snprintf(v2 + n2, sizeof v2 - (size_t)n2, " percent");
                        else v2[n2++] = c[a2];
                    v2[n2] = 0;
                    for (a2 = 0; g.p->label[a2] && a2 < 15; a2++)
                        lab[a2] = (char)tolower((unsigned char)g.p->label[a2]);
                    lab[a2] = 0;
                    say("%s %s, %s", sx_name(DV_SMIX_S(g.dv)), lab, v2);
                } else if (g.dv == DV_MIX && (C.mode == MODE_SESSION || C.mixer) && C.spg == SP_TRACK && g.p->id < MX_NP) {     /* TRACK: "Track 3, pan", then its value (30) */
                    const char *c = strstr(sp, ": ");
                    say("Track %d, %s, %s", g.track + 1, (const char *[]){ "level", "pan", "send A", "send B" }[g.p->id & 3], c ? c + 2 : sp);
                } else if (g.dv == DV_MIX && (C.mode == MODE_SESSION || C.mixer)) say("Track %d %s", g.track + 1, sp);
                else if (c_mac_held(&g) >= 0) {         /* a macro holds it: which (docs/mockups/move-screen 14) */
                    char w[32], u[96];
                    const char *c = strstr(sp, ": ");
                    int a, n = 0;
                    if (c) n = snprintf(u, sizeof u, "%.*s, ", (int)(c - sp), sp);
                    for (c = c ? c + 2 : sp, a = 0; c[a] && n < (int)sizeof u - 10; a++)
                        if (c[a] == '%') n += snprintf(u + n, sizeof u - (size_t)n, " percent");
                        else u[n++] = c[a];
                    u[n] = 0;
                    say("%s, held by %s%s%s", u, c_mac_said(g_owner(&g), c_mac_held(&g), w, sizeof w), c_idle(&g, &why) ? ". " : "", c_idle(&g, &why) ? why : "");
                }
                else if (c_idle(&g, &why)) say("%s. %s", sp, why);      /* a knob that does nothing as things stand says why */
                else say("%s", sp);
            } else if (C.pop == POP_ENC)                /* a knob with no job here: the last knob's card does not stand in for it */
                C.pop = POP_NONE;
        } else if (n == N_VOL_TOUCH && vel)
            volume_turn(0);
        else if (n == N_JOG_TOUCH && vel && C.mode == MODE_NOTE && !C.ov && P.t[C.trk].type == TY_SYNTH && P.t[C.trk].engine == EN_STRUM && P.t[C.trk].layout == LY_STRUM)
            strum_say(C.trk);                           /* STRUM's pads: the chord they fret (docs/DEVICES-PLAN.md 5.4) */
        else if (n == N_JOG_TOUCH && vel)
            say_view();
    }
}

static void c_midi_in(const uint8_t p[4]);
/* The lane owner changed between two events with a return or the master one of the two (the mixer closed with Back or Shift + step 12,
 * the wheel off a return's page, Session Mode's columns): what was bound to the old one ends with it, as view_reset ends it, the mapping
 * view and the steps held, so neither is taken up by the one shown now. A track to a track is its own buttons' business, which end them
 * already (BETA-18-REVIEW-2 T2, T3, docs/M0-AUDIT.md 316, 317) */
static void lo_watch(void)
{
    static int was = -1;
    const int lo = c_lo();
    if (was >= 0 && lo != was && (lo >= FD_NT || was >= FD_NT))
        C.mapv = 0, memset(C.step, 0, sizeof C.step);
    was = lo;
}
void c_midi(const uint8_t p[4])
{
    const int ev0 = g_ev, hush0 = g_hush;               /* (inside an FM-1 event, what it forwards: part of that event, 477; the Move alone: 0, 0) */
    sx_target_sweep();                                  /* (before and after every event: 284) */
    lo_watch();
    g_ev = 1, g_hush = ev0 ? hush0 : 0;                 /* (one event of the surface: a refusal in it said once, and nothing after it: 465) */
    c_midi_in(p);
    g_ev = ev0, g_hush = ev0 ? g_hush : 0;
    sx_target_sweep();
    lo_watch();
}
static void c_midi_in(const uint8_t p[4])
{
    const int st = p[1] & 0xF0;
    g_keep = 0;                                         /* a step for undo that was to begin and did not is not owed by the next thing pressed */
    chain_fix();
    if (p[0] >> 4 == 2) {                               /* cable 2 is the USB port: a keyboard plugged into the Move plays the tracks that listen (docs/M0-AUDIT.md 31) */
        cmd(FC_MIDI_IN, C.trk, -1, p[1], p[2], p[3], 0);
        return;
    }
    if (p[0] >> 4)
        return;                                         /* cable 0 is the surface */
    if (st == 0xB0 && (p[2] == 114 || p[2] == 115)) {   /* its jacks: 115 the way out (0: the speaker plays), 114 the way in (0: the microphone listens) */
        rc_jack_set(p[2] == 114, p[3] != 0);
        return;
    }
    if (st == 0x90) on_note(p[2], p[3]);
    else if (st == 0x80) on_note(p[2], 0);
    else if (st == 0xA0 && p[2] >= N_PAD0 && p[2] < N_PAD0 + 32) {
        const int pad = p[2] - N_PAD0;
        if (g_fad[pad % 8].down >> (pad / 8) & 1) g_fad[pad % 8].press[pad / 8] = p[3] & 127;
        else pad_press(pad, p[3]);
    }
    else if (st == 0xB0) on_cc(p[2], p[3]);
}

static void hold_check(btn *b)
{
    if (b->down && !b->held && C.now - b->t >= FD_HOLD_MS)
        b->held = 1;
}

/* MULTI's instruments are read by another thread (multi.c): what became of each is shown and said when it is known */
static void multi_tick(void)
{
    static unsigned was[FD_NT];
    int t;
    for (t = 0; t < FD_NT; t++) {
        const mu_info *in = mu_about(t);
        const int st = in->state;
        if (in->serial == was[t] || st == MU_LOADING)
            continue;
        if (is_zones(t)) {                              /* ZONES reads its sounds again at each zone added: said only when some are not found */
            if (st == MU_READY && in->missing) {
                toast("NOT FOUND", in->missing > 1 ? "SOUNDS" : "A SOUND");
                say("Track %d: %d of its zones' sounds could not be found", t + 1, in->missing);
            }
            was[t] = in->serial;
            continue;
        }
        if (st == MU_READY) {
            char nm[12];
            snprintf(nm, sizeof nm, "%.9s", in->name);
            toast("LOADED", nm);
            if (in->missing)
                say("Loaded %s on track %d: %d regions. %d of its %d recordings could not be found", in->name, t + 1, in->nreg, in->missing, in->nsmp);
            else
                say("Loaded %s on track %d: %d regions", in->name, t + 1, in->nreg);
        } else if (st == MU_FAILED) {
            toast("CANNOT", "READ IT");
            say("%s", in->why[0] ? in->why : "That instrument could not be read");
        }
        was[t] = in->serial;
    }
}
/* ZONES: the chosen zone is the one the hand last made sound, so its keys and values are on the knobs at once. What
 * the clock plays moves nothing, so a knob turned while a clip plays stays on its zone */
static void zones_tick(void)
{
    static unsigned was[FD_NT];
    const int t = C.trk, z = mu_zone_last(t);
    const unsigned n = mu_zone_count(t);
    if (!is_zones(t) || n == was[t])
        return;
    was[t] = n;
    if (z < 0 || z >= P.t[t].nzone || z == P.t[t].zsel || !C.pad_at || C.now - C.pad_at > 250u)
        return;
    cmdq(FC_ZONE, t, -1, -1, 5, z, 0, 0, 0, 0);
}
/* A key STRUM's strings cannot play is neither shown nor said: the owner, 14 December 2026, "Get rid of the 'No String F#9'
 * device messages" and "Yes, remove it too" (docs/M0-AUDIT.md 221, 222). The engine still counts them (ST_VMISS) */
/* A project with a track soloed, at launch: one message, and said, as the logo closes (docs/mockups/move-screen, round 7;
 * docs/M0-AUDIT.md 217). The solo is kept; this says why the other tracks are silent */
static void solo_notice(void)
{
    int t, n = 0, one = 0;
    char a[16];
    for (t = 0; t < FD_NT; t++)
        if (P.t[t].solo)
            n++, one = t;
    if (!n)
        return;
    if (n == 1) snprintf(a, sizeof a, "TRACK %d", one + 1);
    else snprintf(a, sizeof a, "%d TRACKS", n);
    toast(a, "SOLO");
    if (n == 1) say("Track %d is soloed", one + 1);
    else say("%d tracks are soloed", n);
}
int fd_intro_showing(void);
void c_tick(uint32_t now)
{
    int i, any = 0;
    static int logo = -1;                               /* the logo as it was at the last tick; -1 before the first */
    C.now = now;
    sx_target_sweep();
    if ((C.mode == MODE_SESSION || C.mixer) && C.spg == SP_TRACK && C.pop == POP_ENC && C.pop_enc < MX_NP)
        C.tpar = C.pop_enc;                             /* TRACK: the screen and the pads follow the knob touched */
    {
        const int on = fd_intro_showing();
        if (on == 0 && logo != 0)                       /* it has gone, dissolved after a press or after running out; or there was none: the message has the screen for its second */
            solo_notice();
        logo = on;
    }
    g_keep = 0;
    if (C.mode != MODE_SESSION)
        C.stopm = 0;
    chain_fix();
    sel_sync();
    fad_tick();
    rec_watch();
    br_tick();
    multi_tick();
    zones_tick();
    if (g_baking) {                                     /* a bake asked for here: said when it is done and put away */
        int bt, bp, bm, bn;
        const float *bb;
        if (!d_bake(&bt, &bp, &bm, &bb, &bn)) {
            char a[12];
            snprintf(a, sizeof a, "PAD %d", g_baking);
            g_baking = 0;
            msg("BAKED", a);
        }
    }
    /* The kits' list (docs/M0-AUDIT.md 99). The kit the wheel has rested on is loaded onto the pads, to be played before
     * it is kept: the one tried before it is undone first, so one step of undo stands between the track and the kit it
     * had. The list left by anything but a press: that step is undone, and the track is as it was */
    if (C.ov == OV_LIB && C.lib_kit && C.lib_land && now >= C.lib_land && !C.lib_ask && !C.del.down) {
        const int moves = C.lib_kit == 1 && C.ov_sel >= C.lib_mine;
        char shown[48];
        C.lib_land = 0;
        if (C.kit_prev)
            cmdq(FC_UNDO, -1, -1, -1, 0, 0, 0, 0, 0, 0), C.kit_prev = 0;
        c_ov_item(C.ov_sel, shown, sizeof shown);
        snprintf(C.lib_name, sizeof C.lib_name, "%.23s", moves ? shown : C.browse[C.ov_sel % NBROWSE]);
        snprintf(C.lib_rel, sizeof C.lib_rel, "%s", moves ? C.browse[C.ov_sel % NBROWSE] : "");
        C.lib_ask = LIB_LOAD_KIT, C.lib_t = C.trk, C.lib_prev = 1, C.kit_row = C.ov_sel;
    }
    if (C.kit_prev && !(C.ov == OV_LIB && C.lib_kit) && !C.lib_ask) {
        C.kit_prev = 0, C.lib_land = 0;
        if (cmdq(FC_UNDO, -1, -1, -1, 0, 0, 0, 0, 0, 0))
            say("The kit as it was");
    }
    if (C.sampling && T()->type != TY_AUDIO && T()->type != TY_KIT)      /* the track chosen now is no audio track nor a kit, or a page made this one something else */
        sampling_leave();
    for (i = 0; i < 16; i++) {
        btn *b = &C.step[i];
        any |= b->down;
        if (b->down && !b->held && now - b->t >= FD_HOLD_MS) {  /* the hold window ends: now it is held */
            b->held = 1;
            if (C.mode == MODE_NOTE && !c_loop_mode() && c_lo() < FD_NT) {     /* (a strip's held step: no audition, it plays no note; 256) */
                const fd_clip *c = c_clip();
                const int s = C.spage[C.trk] * 16 + i;
                if (!Q.playing && m_step_notes(c, s, 0))
                    cmd(FC_AUDITION, C.trk, T()->clip_sel, s, T()->type == TY_KIT ? kit_pitch() : 0, 0, 0);     /* a kit's steps are the chosen pad's: that pad alone */
                if (m_step_notes(c, s, 0))
                    set_last(c, s);
                say_view();
            } else if ((C.mode == MODE_NOTE || c_lo() >= FD_NT) && !c_loop_mode())     /* a strip's held step is said as a track's is, in Session Mode on its page too (BETA-18-REVIEW B3, 291; S1, 311) */
                say_view();
        }
    }
    for (i = 0; i < 4; i++) {
        btn *b = &C.trkb[i];
        if (b->down && !b->held && now - b->t >= FD_HOLD_MS) {
            b->held = 1;
            if (!c_sview())                             /* (a strip's button: its name was said as it was pressed, 263) */
                say("Track %d, %s", C.bank * 4 + i + 1, P.t[C.bank * 4 + i].name);
        }
    }
    pl_tick();
    if (C.back.down && !C.back.held && !C.back.used && now - C.back.t >= FD_HOLD_MS) {
        C.back.held = 1;
        home();
    }
    if (C.shift.down && !C.shift.held && !C.shift.used && now - C.shift.t >= FD_HOLD_MS) {
        C.shift.held = 1;
        say("Shift");
    }
    if (C.toggle.down && !C.toggle.held && !C.toggle.used && now - C.toggle.t >= FD_HOLD_MS) {
        C.toggle.held = 1;
        say("Shift");
    }
    if (C.mode == MODE_NOTE && C.loop.down && !C.loop.held && !Q.fill && now - C.loop.t >= FD_HOLD_MS) {     /* (a strip's too: 255) */
        C.loop.held = 1;
        if (!C.loop.used)
            loop_pop();
    }
    hold_check(&C.copy);
    hold_check(&C.del);
    hold_check(&C.mute);
    for (i = 0; i < 10; i++)
        any |= C.touch[i];
    if (!any)
        C.edit_open = 0;
    for (i = 0; i < 8; i++)                             /* a touched knob keeps the screen */
        if (C.touch[i] && C.pop == POP_ENC && C.pop_enc == i)
            C.pop_until = now + 1000u;
    if (C.touch[8] && C.pop == POP_TEXT)
        C.pop_until = now + 600u;
    for (i = 0; i < 32; i++)                            /* a layer held, played alone: its pad's layers stay up */
        if (C.padlay[i] && C.pop == POP_LAYER)
            C.pop_until = now + 1200u;
    if (C.pop && now >= C.pop_until)
        C.pop = POP_NONE;
    C.tbelt_off *= 0.72f;
    C.belt_off *= 0.72f;                                /* the belt's slide: a spring, home in under a fifth of a second */
    C.sbelt_off *= 0.72f;
}

int c_leave(void) { return C.leave; }

void c_power(void)                                      /* the power button: Setup, on Exit to Move */
{
    ov_open(OV_SETUP);
    C.ov_sel = 1;
    ov_say();
}

void c_init(void)
{
    int t;
    memset(&C, 0, sizeof C);
    C.spm = -1;                                         /* (SPECTRUM's marker: off) */
    memset(C.padpitch, -1, sizeof C.padpitch);
    C.last_page_click = C.last_pad_click = C.last_trk_click = C.last_shpad_click = -1;
    for (t = 0; t < FD_NT; t++)
        C.dev[t] = DV_SOUND;
    C.load_all = -1;
    C.rec_pad = -1;
    C.ov_step = -1;
    c_padfn_set(100 << 1 | 1 << 8 | 1 << 10);           /* played, 100 when fixed, linear, medium: until the settings file says otherwise */
}

void c_describe(char *out, int cap)
{
    const fd_clip *c = c_clip();
    char snd[40];                                       /* what the chosen pad (or the sampler) holds, by name, as one word */
    int i;
    snprintf(snd, sizeof snd, "%s", T()->type == TY_KIT || T()->type == TY_SAMPLER ? c_pad_name(C.trk, T()->type == TY_KIT ? T()->pad_sel : 0) : "-");
    for (i = 0; snd[i]; i++)
        if (snd[i] == ' ')
            snd[i] = '_';
    if (!snd[0])
        snprintf(snd, sizeof snd, "-");
    snprintf(out, (size_t)cap,
             "mode=%s trk=%d bank=%d dev=%d in=%d page=%d spage=%d play=%d rec=%d step=%d clip=%d pclip=%d loop=%d "
             "ov=%d mixer=%d trig=%d shift=%d nn=%d nl=%d la=%d len=%d pages=%d speed=%d feel=%d bpm=%.1f voices=%d "
             "type=%d oct=%d speech=%d fx=%d off=%d pad=%d lay=%d snd=%s osel=%d prev=%d src=%d strip=%d/%d/%d/%d samp=%d rst=%d rfrom=%d ain=%d io=%d/%d au=%d ovn=%d eng=%d proj=%s rt=%d/%d/%d/%d/%d rts=%u/%d/%u ret=%d/%d tset=%d cur=%d toast=%s/%s mfx=%d%d%d%d moff=%d mods=%d%d%d%d%d%d%d%d modoff=%d nmap=%d mapv=%d zn=%d/%d/%d/%d/%d xp=%d bh=%d/%d/%d/%d/%d sxp=%d/%d/%d sxs=%d/%d/%d sxn=%d/%d/%d",
             C.mode == MODE_NOTE ? "note" : "session", C.trk + 1, C.bank, C.dev[C.trk], C.indev[C.trk],
             C.page[C.trk][C.dev[C.trk]], C.spage[C.trk], Q.playing, Q.rec, q_step(C.trk), T()->clip_sel,
             Q.tr[C.trk].clip, c_loop_mode(), C.ov, C.mixer, C.trig_view, c_shift(), c->nn, c->nl, c->la, c->len,
             c->pages, c->speed, c->feel, (double)P.bpm, d_voices(), T()->type, T()->oct, P.speech, m_insert_n(T()), T()->off,
             (T()->pad_sel & (FD_NPAD - 1)) + 1, T()->layout, snd, C.ov ? C.ov_sel : -1, C.br.struck, T()->slot[T()->pad_sel & (FD_NPAD - 1)].src, (int)lroundf(T()->slot[T()->pad_sel & (FD_NPAD - 1)].strip[PS_CHOKE]),
             (int)lroundf(T()->slot[T()->pad_sel & (FD_NPAD - 1)].strip[PS_ENTRY]), (int)lroundf(T()->slot[T()->pad_sel & (FD_NPAD - 1)].strip[PS_S1] * 100),
             (int)lroundf(T()->slot[T()->pad_sel & (FD_NPAD - 1)].strip[PS_S2] * 100), C.sampling, rc_get()->state, C.rec_src, T()->ain, T()->afrom, T()->mon, c->au, C.ov ? C.ov_n : 0, T()->engine, st_project_name(),
             T()->nomst ? m_route_first(T()->outs) : 0, m_route_first(T()->evs), T()->mo, T()->mi, T()->ain, (unsigned)T()->outs, T()->nomst, (unsigned)T()->evs,
             P.ret_ins[0] ? FD_RET_INS + P.ret_ins[0] : P.ret[0], P.ret_ins[1] ? FD_RET_INS + P.ret_ins[1] : P.ret[1],     /* what the returns hold, as RETURN_SET says it */
             C.tset, C.ov ? c_ov_cur(C.ov_sel) : -1,
             C.now < C.toast_until ? C.toast[0] : "-", C.now < C.toast_until ? C.toast[1] : "-",
             T()->mfx[0], T()->mfx[1], T()->mfx[2], T()->mfx[3], T()->moff,
             T()->mod[0], T()->mod[1], T()->mod[2], T()->mod[3], T()->mod[4], T()->mod[5], T()->mod[6], T()->mod[7], T()->modoff, T()->nmap, C.mapv,
             T()->nzone, T()->zsel, (int)T()->zone[T()->zsel % FD_NZONE][ZF_LO], (int)T()->zone[T()->zsel % FD_NZONE][ZF_HI], (int)T()->zone[T()->zsel % FD_NZONE][ZF_ROOT],     /* ZONES: how many, the chosen one, its keys */
             (int)lroundf(md_expr(C.trk, XS_PRESS) * 127),      /* the hand's pressure on the chosen track (JUNE, docs/DEVICES-PLAN.md 5.1) */
             c_trk_clip()->nn, c_trk_clip()->nl, c_trk_clip()->len, c_trk_clip()->pages, Q.tr[C.trk].clip,      /* the chosen track's own clip, whatever the steps show: the track behind the strips (256) */
             Q.sx[0].clip, Q.sx[1].clip, Q.sx[2].clip, Q.sxcur[0], Q.sxcur[1], Q.sxcur[2], m_sx_n(&P, 0), m_sx_n(&P, 1), m_sx_n(&P, 2));     /* (.. and how many effects each holds: 264) */          /* the strips' playing clips, and the step each plays */
}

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
