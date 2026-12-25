/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* The focus record (docs/ARCHITECTURE.md 6): where the player is and what is held. The control layer writes it; the
 * screen, the lights and the words are functions of it and the model. */
#ifndef FD_CTL_H
#define FD_CTL_H

#include "core.h"

typedef struct { uint8_t down, held, used; uint32_t t; } btn;

enum { MODE_NOTE, MODE_SESSION };
enum { OV_NONE, OV_SETUP, OV_TEMPO, OV_BROWSE, OV_TYPE, OV_FX, OV_FXOPT, OV_RET, OV_SEQ, OV_TOOLS, OV_SRC, OV_SHEET, OV_LIB, OV_PROJ, OV_LAYOUT, OV_ENGINE, OV_PTOOLS, OV_PADFN, OV_PMENU, OV_NAME, OV_ADDI, OV_TRACK, OV_TRKTO, OV_MACRO, OV_ROUTE, OV_MFX, OV_MFXOPT, OV_MOD, OV_MODOPT, OV_MODMAP, OV_PATCH, OV_WTAB, OV_PAGES, OV_RECM, OV_ARRI, OV_STN };     /* OV_ARRI: an arranger item's list, Shift + a press (622) */
/* what a click on a list's row does, which the cursor at its left shows (docs/M0-AUDIT.md 89) */
enum { CUR_BACK, CUR_OPEN, CUR_NEW, CUR_USE, CUR_DO, CUR_CHOICE, CUR_VALUE, CUR_SOUND, CUR_PRESS, CUR_READ };
/* what the controls ask of app.c about the person's own presets and kits, which are files (docs/M0-AUDIT.md 44) */
enum { DC_NONE, DC_SYNTH, DC_PAD, DC_SAMPLER, DC_FX, DC_MFX, DC_MOD };
enum { LIB_NONE, LIB_SAVE_PRESET, LIB_LOAD_PRESET, LIB_SAVE_KIT, LIB_LOAD_KIT, LIB_FORGET_PRESET, LIB_FORGET_KIT };
/* .. and about the projects, which are folders (docs/M0-AUDIT.md 45) */
enum { PROJ_NONE, PROJ_OPEN, PROJ_NEW, PROJ_COPY, PROJ_FORGET, PROJ_SAVE, PROJ_INCR, PROJ_SAVEAS, PROJ_RENAME, PROJ_DEMO, PROJ_FILE, PROJ_SAFE };     /* DEMO: a new project holding the demo; FILE: one holding what a page sent (fd_proj_file): 606; SAFE: a project's safety copy, opened as a project of its own (607) */
#define NM_TRACK 100                                    /* what a name being written is for, beside the PROJ_*: the chosen track */
#define NM_MACRO 101                                    /* .. and the kit's macro turned last (docs/M0-AUDIT.md 100) */
#define NM_CLIP 102                                     /* .. an arranger item's clip (622) */
/* the Tools belt (Shift + Step 13): what the engine's step tools do to the clip's loop (cmd.def, STEP_TOOL) */
enum { TOOL_EUCLID, TOOL_ROTATE, TOOL_SHIFT, TOOL_REVERSE, TOOL_INVERT, TOOL_DENSITY, TOOL_QUANT, TOOL_SLICE, TOOL_N };       /* TOOL_SLICE: an audio clip's one tool (docs/M0-AUDIT.md 127) */
int c_tool_at(int i);                           /* the tool on row i of the Clip Tools list: an audio clip has its own */
extern const char *const TOOL_NAME[TOOL_N];
/* a lane's own values, shown as the last page of a kit's LANES sequencer: ids past the sequencer's own */
enum { LN_LEN = SQ_NP, LN_SPEED, LN_DIR, LN_NP };
/* on the belt, beside the DV_* that are devices: the + after a track's effects, where one more can go */
#define DV_ADD DV_ALL
#define DV_ROUTE (DV_ALL + 2)           /* a knob's target only: one of the track's routes (docs/M0-AUDIT.md 47) */
#define DV_MACRO (DV_ALL + 3)           /* a knob's target only: one of a kit's macros (docs/M0-AUDIT.md 99) */
#define DV_ZONE (DV_NBELT + 1)           /* a knob's target only, past every number a device or a box of the belt has: the chosen zone of a ZONES track, or its group (docs/DEVICES-PLAN.md 4) */
#define DV_SHAPE (DV_NBELT + 2)          /* a knob's target only: a fret of the chord STRUM's strings follow, as its shape is kept (review E8) */
#define DV_CRP (DV_NBELT + 3)            /* a knob's target only: one of CHORALROOT's numbers kept in its data (PATTERN, SWING...; review G) */
#define DV_STRIP (DV_ALL + 1)           /* a knob's target only: the chosen kit pad's routing (its sends, its way in, its choke group) */
#define DV_MADD (DV_MFX4 + 1)           /* the + after a track's MIDI effects, before its sound, where one more can go (docs/DEVICES-PLAN.md 1.1.1) */
#define DV_MODADD (DV_MOD8 + 1)         /* the + after a track's modulators, past MIX (docs/DEVICES-PLAN.md 1.2.2) */
#define DV_MACS (DV_MODADD + 1)         /* the track's macros, the first box of the belt (docs/mockups/move-screen 15) */
#define DV_NBELT (DV_MACS + 1)        /* past every number a box of the belt has */
#define NCHAIN (FD_NINS + FD_NMFX + FD_NMOD + 7)  /* the most boxes a track's belt has: its macros, SEQ, its MIDI effects, their +, the sound, its effects, the +, MIX, its modulators, their + */
enum { POP_NONE, POP_ENC, POP_TEXT, POP_LOOP, POP_LAYER, POP_CLIP, POP_ARR };    /* POP_ARR: an arranger's card (docs/mockups/arranger-move): name, picture, value */    /* POP_CLIP: the track's clips, for a moment after one is chosen in Note Mode (docs/M0-AUDIT.md 98) */
    /* POP_LAYER: the chosen pad's layers, for a moment after a press among them (docs/M0-AUDIT.md 82) */
/* Session Mode's belt, and the mixer's: the clips, the chosen track's strip, a value of every track (its level, its pan,
 * what it sends to return A and to return B), then the two returns' effects and the master, which are the project's */
enum { SP_CLIP, SP_TRACK, SP_LEVEL, SP_PAN, SP_SA, SP_SB, SP_RA, SP_RB, SP_MASTER, SP_N };
extern const char *const SP_NAME[SP_N];
#define NBROWSE 400

/* pad: a kit's step is taken for one pad alone (docs/M0-AUDIT.md 164): which; -1: a step whole */
typedef struct { uint8_t n, nl, has; fd_note note[FD_CHORD]; fd_trig trig; fd_lock lock[8]; int8_t off, pad; } cb_step;

typedef struct {
    uint32_t now;
    int mode, trk, bank;
    int dev[FD_NT], indev[FD_NT], page[FD_NT][DV_NBELT], spage[FD_NT + 3];     /* spage: the page shown of each lane owner's clip, a track's or at FD_NT + s a strip's (255) */
    int ghost;                          /* the page shown was reached with Right, past the clip's end */
    btn shift, toggle, copy, del, mute, loop, back, undo, play, plus, minus, left, right, jogc, rec;
    btn trkb[4], step[16];
    /* Capture held: the list of the track's devices and their pages on the pads (docs/mockups/move-screen 22 to 26). capb:
     * the button, down with a hold to wait for; pl_*: the track it opened on, the device and the page marked, whether the
     * mark was moved, whether it is pinned, when the mark last moved */
    btn capb;
    int pl_t, pl_dv, pl_pg, pl_moved, pl_pin;
    int pl_mix;
    int tpar;
    int mix_from;
    int mixbank, strk;
    int sview;
    /* the mixer's pages 6, 7 and 8, the strips (docs/mockups/move-screen 34 B): at the page (0), in its chain (1), in the marked
     * effect's pages (2); the box marked in the chain (0 MIX, 1.. an effect, then the +); each place's page */
    int sxin[3], sxsel[3];
    uint8_t sxpg[3][4];
    uint8_t sxqpg[3];                   /* a strip's SEQ: its page shown, TRIG or CLIP (243) */
    uint8_t sxmpg[3][FD_NMOD], sxmacpg[3];      /* .. its modulators' pages shown, its macros' (248) */
    int8_t mod_sx;                      /* the modulator list was opened on strip mod_sx - 1; 0: on the chosen track (248) */
    int8_t fx_sx;                       /* an effect's options list (OV_FXOPT) opened on strip fx_sx - 1's effect at fx_at; 0: the chosen track's (264) */
    int pl_sx;                          /* the mixer's page list on a strip: the box of its chain marked (0 MIX) */                       /* the pad mixer was opened from Session Mode: leaving it goes back there (docs/mockups/move-screen 31) */                           /* the mixer's TRACK page: the value it shows, on the screen and the pads, the last knob touched (MX_*; docs/M0-AUDIT.md 223) */                         /* the mixer's pages (Session Mode, the mixer): pl_dv a page of SP_*, pl_pg a marked return's own page or -1 (29) */
    uint32_t pl_at;
    int8_t padpitch[32];                /* what each pad is sounding, -1: nothing */
    uint8_t padtrk[32];
    int8_t padlay[32];                  /* a pad that is playing a layer alone: that layer's kit pad + 1, 0: none */
    int shift_latch, loop_latch, mixer;
    int stopm;                          /* Session Mode: Loop's stop mode is on (docs/mockups/move-screen 20) */
    uint32_t shift_up, plus_rep, minus_rep;
    int trig_view, trig_ret_dev, trig_ret_in;           /* trig_view: 1 TRIG, 2 BEND after it (ctl_shape.c, 809) */
    int nb_sel;                                         /* BEND, a step held: the note its pad chose, one more than its pitch; 0: all of them */
    int arp_began;                                      /* an ARP's held step: its undo step named, this hold */
    uint16_t arp_down;                                  /* the ARP's steps held on its front */
    uint8_t cr_down, cr_t, cr_sl;                                    /* CHORALROOT's chord keys held on its front's steps (LOCK off: down while held) */
    uint8_t gr_voice;                                   /* GRIII's voice chosen on its front: its steps on the step buttons */
    int pads_view;                                      /* Shift + Step 9: the pads' own page, off the belt: their scale, root and octave */
    int tset;                                           /* Shift + Step 3: the chosen track's settings, a page over the view */
    int ov_step;                                        /* the step whose shortcut opened the list shown; -1: none did */
    uint8_t lay_row[6], lay_was;                        /* the pad layouts listed (Shift + Step 8), and the one the track had as the list opened */
    int8_t pbase[FD_NT];                                /* a kit in PITCHES: how far off the pad's own pitch the lowest of the sixteen is, in semitones. Plus and Minus move it by octaves */
    uint8_t ptool[6];
    /* How the pads answer the hand (Shift + Step 10, docs/M0-AUDIT.md 89): the host's own, kept with how it speaks.
     * Every pad struck is as hard as pf_level (pf_fixed), or as hard as it was struck, made more or less of
     * (pf_sens: 0 low, 1 medium, 2 high) and bent (pf_curve: 0 soft, 1 linear, 2 hard) */
    int pf_fixed, pf_level, pf_curve, pf_sens;
    int ov_edit;                                        /* a list's value row is open: the wheel sets the value until the next click */
    uint32_t ov_open_t;                                 /* when the list shown was opened */                                   /* the Tools listed (Shift + Step 13), PT_* */
    int touch[10];                      /* encoders 1-8, Volume, the wheel */
    /* what has the screen for a second */
    int pop, pop_enc;
    uint32_t pop_until, pop_turn_until, pop_value_at;  /* pop_value_at: a touched knob's line turns to its value */
    char pop_label[16], pop_num[16], pop_unit[8];
    float pop_v;
    char toast[2][20];
    char page_addr[40];         /* where the page is served, as the host said it; empty: this host serves none */
    uint32_t toast_until, belt_until, sbelt_until, pname_until;
    uint32_t pad_at;                                    /* when a pad was last pressed by hand (ZONES follows what the hand plays) */
    uint32_t pstrip_until, rstrip_until, schead_until;  /* the pages' strip along the bottom, of a device and of a return; SCOPE's header and strip over its picture (docs/mockups/move-screen 2, 9) */
    int scb;                                            /* Session: the scene Copy remembered while it is held, one more than its number; 0 none */
    uint32_t pflash_until, tpop_until;                  /* the page flash under a touched knob; the track popup */
    int tpop_trk;
    float belt_off, sbelt_off;
    int ov, ov_sel, ov_n;
    int tool_amt[TOOL_N];               /* the Tools belt: each tool's amount, as its knob left it */
    float tbelt_off;
    int fx_at;                          /* the list of effects: the place the chosen one goes to in the chain; -1: a new one, at the end */
    int pt_src;                         /* QUARTET's PATCH: the output chosen in a cable's FROM, for its TO (docs/DEVICES-PLAN.md 5.2) */
    uint8_t fx_kind[48];                /* .. and the kinds it lists, in the registry's order */
    int scene_top, spg;
    uint8_t rpg[2];                     /* a return that holds an effect of the chains': the page of its values the knobs have (docs/M0-AUDIT.md 111) */
    /* the clipboards */
    cb_step cb[16];
    int cb_n, cb_hold, cb_cut, cb_armed, cb_trk, cb_clip;
    uint32_t cb_mark[8];                /* the steps marked as copied, a bit a step */
    int ccb_has, ccb_t, ccb_c;
    int ccb_hold, ccb_wait, ccb_cut;    /* a clip copied in this hold of Copy; the paste waits for the next plain press on an empty slot; a clip cut in this hold of Delete (docs/BETA19-SPEC.md 2) */
    int pcb_has;
    /* the last notes: what a click on an empty step enters */
    uint8_t last[FD_NT][FD_CHORD], lastv[FD_NT][FD_CHORD], nlast[FD_NT], chording[FD_NT];
    /* a name being written with the wheel (OV_NAME, docs/M0-AUDIT.md 92): its letters so far, the one under the wheel
     * (0: done), and what it is for (a PROJ_*) */
    char nm[13];                                /* (ten letters; a macro's twelve) */
    uint8_t nm_ch, nm_for;
    /* .. as it is written since docs/M0-AUDIT.md 98: the wheel moves a mark along the name (nm_pos, 0 to its length);
     * a press opens the mark's letter for the wheel (nm_edit); Right chooses the tick (nm_ok); knob 8 makes names up,
     * kept in a list it goes back through (nm_hist, nm_hn of them, nm_hi the one shown; the first is the name come in with) */
    uint8_t nm_pos, nm_edit, nm_ok, nm_hn, nm_hi, nm_strip;
    char nm_hist[12][12];
    uint32_t nm_seed;
    uint8_t lane_all;           /* Loop held on a kit under LANES: 1 the pads set every lane, 0 the chosen pad's alone */
    int8_t lastsemi[FD_NT];     /* a kit: how far off its pitch the last pad was struck (PITCHES). A step put in takes it */
    int acc[10];
    int last_page_click, last_pad_click, last_trk_click, last_shpad_click;
    uint32_t t_page_click, t_pad_click, t_trk_click, t_shpad_click;
    int leave, edit_open;
    int load_all;                       /* asked of app.c, which may touch files: a track's sounds read again; one more than the track */
    /* keeping (docs/DESIGN.md 6.8, docs/M0-AUDIT.md 44) */
    /* What the Move's controls were missing (docs/M0-AUDIT.md 99) */
    uint8_t col_run;                                    /* a colour has been chosen in this visit to the track's list (599) */
    uint16_t afol_was; uint8_t afol_seen;               /* who followed the arrangement at the last look (599) */
    struct { uint8_t on, dv; int16_t t, id; uint32_t in; } held[8];     /* what each knob touched holds for the lanes, as it was when it was touched (599); in: a pad's sound or its routing, by its own id (815) */
    int snd_on, snd_t, snd_c, snd_place, snd_said;      /* a sound on its way into an audio clip (588): waited for, its track, clip and place; said already (Grab) */
    uint32_t snd_until, snd_next;
    char snd_name[24];
    int grab, grab_ask, grab_t, grab_bars, grab_place;  /* Grab is armed; asked of app.c: one more than the place; its track; how many bars */
    int set_grab, set_count, set_clock, set_recq, set_metro;
    int set_wheel;                      /* settings, WHEEL: 0 ONE DEVICE, 1 ALL DEVICES, inside a device's pages the wheel goes on to the next device's (docs/mockups/move-screen 33) */
    int set_fm1;                        /* the FM-1 control surface (core/fm1.c): 1 the host looks for one; 0 it opens nothing for it (the default) */  /* the host's own settings: how many bars Grab takes (0 to 3: 1, 2, 4, 8); notes recorded put on their steps; the metronome's level, 0 to 2 */
    int tcb;                            /* a track copied with Copy and its button: one more than it; 0 none */
    int spm, spm_t, spm_dv;             /* SPECTRUM's marker (docs/DEVICES-PLAN.md 10.8): its bar, 0..31, or -1 off; on which track and device */
    int rt_notes;                       /* the list of places a track's sound goes (0) or its notes go (1), opened from ROUTES (docs/M0-AUDIT.md 137) */
    int8_t rt_row[FD_NT + 1];           /* .. its rows: 0 the master, 1 + u track u */
    int trkto_for;                      /* the list of the other tracks was opened by SLICE TO KIT: how many slices; 0: by COPY TO */
    int sline;                          /* the slice whose line the wheel last moved, shown tall for a moment */
    uint32_t sline_until;
    char *dcb;                          /* a device copied (docs/M0-AUDIT.md 127): its preset's text, from malloc; 0 none */
    int dcb_n, dcb_kind, dcb_what;      /* its length; DC_*; the instrument (EN_*) or the kind of effect it is */
    char dcb_name[16];
    uint8_t trow[12];                   /* the track's list: what each row is, TR_* */
    uint8_t trow_sx;                    /* .. shown for a return or the master (Shift + step 3 among them, 281): 1 + its strip; 0 a track's */
    uint8_t mm_row[FD_NMAP];            /* MAPPINGS (a modulator's): each row's mapping, its place in the track's */
    int mapv, map_src[ML_N];            /* the knobs set how far the page's values follow a source: 1 a random one, 2 the hand, 3 a macro, 4 a modulator; and the source chosen of each */
    int kit_prev, kit_row, lib_prev;    /* the kits' list: the kit under the wheel is on the pads, to be played before it is kept (its row); the load asked for is such a one */
    uint32_t lib_land;                  /* .. and when the wheel has rested long enough for it */
    int ov_col;                         /* the colour of the project under the wheel in the projects' list */
    uint8_t sheet[16];                   /* what a device's sheet lists, SH_* */
    int lib_kit, lib_place;             /* the list shown: kits, or presets; and the place a preset goes to: under 0 the instrument, else the effect there */
    int lib_tone;                       /* .. the presets listed are FM TONE's: after the person's own (lib_mine of them) come FIZZ's factory sounds (docs/M0-AUDIT.md 102) */
    int lib_fxk;                        /* .. an effect's, which has factory presets after the person's own (ECHO's CAT DELAY): its kind; 0 none */
    int lib_mine;                       /* .. of the kits listed, how many are the person's own: the rows after them are the Move's (docs/M0-AUDIT.md 64) */
    char lib_osub[48];                  /* .. racks: the other kind's folder, its racks listed after the track's own kind's, from lib_mine on (docs/DEVICES-PLAN.md 7.4) */
    int lib_conv;                       /* .. one of those asked for: 1 + its row, until a press converts the track or Back says no */
    int lib_fxat;                       /* .. racks: the rows from this one on are effects racks, in "fx-chains" (281); -1 none */
    int lib_fxt;                        /* .. and what one loads onto: a track, or FD_NT + s a return or the master */
    int rep_ask;                        /* SAVE REPORT pressed: app.c writes the file, then c_report_done (docs/DEVICES-PLAN.md 8) */
    char lib_rel[160];                  /* .. and, asked to load one of the Move's: its folder and file among them; "" for one of the person's */
    int lib_ask, lib_t;                 /* asked of app.c: LIB_*, for that track */
    char lib_sub[48], lib_name[24];     /* .. the folder under the data folder, and the name (a new one's: what it begins with) */
    int syn_trk, syn_dev[FD_NT], syn_on;        /* the chosen track and each track's chosen device as last agreed with the project (sel_sync) */
    int proj_ask;                       /* asked of app.c: PROJ_* */
    char proj_name[64];                 /* .. the project's folder */
    int sure;                           /* what a second press would do: 1 + the list's item; 0 nothing */
    uint32_t sure_until;
    /* Sampling Mode (docs/DESIGN.md 10, docs/M0-AUDIT.md 43) */
    int sampling, rec_src;              /* the layer is up; what it records from, RS_* */
    int rec_ask, rec_t, rec_c;          /* asked of app.c, which may take the time: a recording begun. One more than its source; the track and the clip */
    int rec_seen, rec_wt, rec_wc, rec_au;       /* a recording seen under way: where, and what its clip played before */
    int rnew, rnew_seen;                        /* a new clip the Move's Record began (REC_CLIP): track * 16 + slot + 1, 0 none; seen playing (beta 19 1) */
    int rec_pad;                        /* the pad that began the recording, while it is still down; -1 */
    int rec_rn;                         /* .. and it is a render of the loop: 1, 2 onto a track made for it (805) */
    int rec_slot;                       /* asked of app.c with rec_ask: a kit's pad to record into; -1: an audio track's clip */
    uint32_t rec_pad_t, howl_until;     /* when that pad went down; until when a second press lets the input be heard beside the speaker */
    char browse[NBROWSE][160];
    int nbrowse;
    uint8_t proj_col[NBROWSE];          /* in the projects' list: each row's colour as its file had it when the list was read (docs/M0-AUDIT.md 484) */
    /* the sound browser (docs/M0-AUDIT.md 62). Where it is: place -1 the top, 0 the starter sounds, 1 the person's own
     * samples, 2 the Move's library, and rel the folder inside that; what kind each row is (BR_*); the pad or sampler
     * it loads onto (slot -1: an audio track, loaded only by a press) and what that held when the browser opened;
     * the row whose sound the pad holds now; and the times things are due: land, the wheel came to rest on a sound;
     * strike, the sound is to be heard once (the clock stopped); off, that note ends; moved, the list last moved */
    struct { int place, t, slot, changed, loaded, dir, multi, zones, had, waslen; char rel[400], was[160]; uint8_t kind[NBROWSE]; int8_t root[3];       /* (multi: it lists instruments for MULTI, and loads one only at a press. waslen: how much of its sound a radio's station played, 808) */
             uint32_t land, strike, off, moved; int note_t, note_p, struck; } br;
    uint32_t tap[4];
    /* The arranger on the Move (docs/mockups/arranger-move/NOTES.md, M0-AUDIT 620). sarr: Session Mode's wheel stands on ARRANGE, the box
     * before SESSION, which waits for a press; arr: Session Mode's page is the arranger (the Session button comes back to it); at: the
     * first place on the pads, in 64ths of a bar's sixteenth (a quarter of a sixteenth); zoom: what a pad is, AZ_*; row: the first row
     * on the pads (0, 4, 8: tracks 1 to 4, 5 to 8, the returns and the master); sx: the row chosen is a strip's, one more than it; 0: it is the chosen track's, C.trk, and no
     * other (c_arr_row, 650); fol:
     * the view follows the playhead a screen at a time */
    int sarr, arr, arr_row, arr_sx, arr_fol;
    int32_t arr_at;
    int arr_lpa, arr_lpn;              /* the song's last loop, kept while it is off (sixteenths): Loop brings it back */
    int arr_zoom;
    /* Shift + a double click of Session (docs/mockups/arranger-move, decided 2 and 7): the first click's release, waiting for the window;
     * and where the shortcut came from, to go back to: its mode, whether Session Mode showed the arranger, the returns, a mixer, the belt */
    uint32_t sm_up;
    int sm_wait, sm_eat, sm_from, sm_mode, sm_arr, sm_sview, sm_mixer, sm_spg, sm_mixbank, sm_samp;
    uint32_t arr_pdown;
    /* the arranger's items (622): the chosen ones, by row and first sixteenth; the header's name for a second; an item or an empty pad held
     * (ah_on 1, 2): its pad, row, place, how far the wheel and Plus / Minus have taken it, whether the hold window passed, called off by Back;
     * a knob of the chosen item turned and not let go (ak_on 1 START .. 4 CLIP) and its value; the clipboard ARR_GROUP holds (acb), its first
     * row, the item copied (blinking) and a paste waiting; an empty pad's clips to lay (al_*); what a CLIP card draws */
    struct { int8_t row; int at; } arr_sel[256];
    int arr_nsel;
    char arr_tag[16];
    uint32_t arr_tag_until, ah_t, acb_t;
    int ah_on, ah_pad, ah_row, ah_at, ah_dt, ah_dr, ah_used, ah_held, ah_cancel, ak_on, ak_val;
    int ah_vat, ah_vrow;                /* the view as a clip was taken into the hand: Back gives it back (802) */
    int toast_cut;                      /* the message is what was done and to which clip: the second is cut to what fits; else it is left off where it does not (802) */
    int bh_on, bh_at, bh_n;             /* a step held for bars: which, one more; from which sixteenth; how many go in, under 0 are cut out (803) */
    int in_on, in_at, in_show, set_own; /* a step pressed with Copy held: which, one more; where; shown as it would be; ITS TRACKS go later, not all (kept with the Move's settings: 804) */
    int rn_on, rn_row, rn_new, rn_k, rn_play;      /* RENDER (805): 1 the wheel picks its track, 2 it plays; that track, made an audio track for it, the choice's number; the engine has begun */
    int ah_dl, ah_len, ah_edge;         /* .. its ends set by a second pad: how far its start went from where the move puts it, its length (0: as it is), the end set last (1 its
                                         * end, 2 its start); all of the hold is sent as it is let go (662) */
    int ak_row, ak_at;                  /* the item the turned knob is of (678) */
    int8_t arr_btn[4];                  /* the row each track button named as it was pressed, one more; 0 none (666) */
    int acb_fresh, acb, acb_row, acb_wait, acb_mrow, acb_mat;
    int al_n, al_cur, al_len, al_set;   /* (al_set: a second pad set the length, 663) */
    uint8_t al_list[16];
    /* an item's own clip open in Note Mode (c_oclip, 650): its track, its slot (0 none: an own clip's is 16 or more), and the session clip the track
     * had chosen as it was opened */
    int oc_t, oc_c, oc_sel;
    int arr_nmrow, arr_nmclip;
    /* the chosen row's lanes (623): open, the one shown; a step or a pad held (ln_hs, ln_hp: which, -1 none), whether this hold has changed
     * anything yet (its first change is the step of undo), and the ramp under way: from, to, their values, BEND */
    int ai_item, ai_row, ai_at;         /* the open list is an item's: its row and place (658); 0: the song's */
    int al_new;                         /* the lay list ends with NEW CLIP */
    int rtl_full;                       /* .. and it held something when last looked at (669) */
    int set_song, rtl_t, rtl_c;         /* SONG in the RECORD list at WRITE; the track a clip grows on the timeline of, one more, and its slot (624) */
    int ln_on, ln_sel, ln_hs, ln_hp, ln_did, rp_on, rp_a, rp_d, rp_bend;
    float rp_v0, rp_v1;                 /* the arranger's pads down, a bit a pad: white while pressed */
    char arr_card[3][16];               /* POP_ARR: the card's name, its value, and its picture (AC_*) in [2][0] */
    int ntap;
    /* BRACKISH (docs/M0-AUDIT.md 760, core/ctl_brackish.c): the tank its pictures show, 1 to 8, 0 the one struck last; and what a hand did to it last,
     * BKA_*: when, on which track, the side or how many values it moved, how many times yet. (jogc: the wheel pressed inside its pages) */
    uint8_t bk_front[FD_NT], bk_act, bk_t;
    uint32_t bk_at;
    int bk_n, bk_count;
    /* BAD RECEPTION's kept pads (docs/M0-AUDIT.md 808, core/ctl_badrec.c): the one held, one more; its track; it has kept already; it was full as it was pressed; when.
     * (its throws by hand are shown by the numbers above) */
    uint8_t rx_pad, rx_trk, rx_done, rx_full, rx_stn;  /* rx_stn: the station its list, Grab and the sound browser are on, 0 to 7 */
    uint32_t rx_t;
    /* a scene for the station (808): 1 its list shows the scenes, 2 one plays and is recorded; it has begun; how many had been kept as it was asked for; the radio, the scene and its bars; the list's scenes */
    uint8_t rx_sc, rx_play, rx_st, rx_scene, rx_bars, rx_row[FD_NC];
    uint8_t rx_lt;                                     /* the track its list, STATIONS, was opened on */
    int rx_were;
} fd_ctl;

extern fd_ctl C;

typedef struct { int track, dv; const fd_dev *d; const fd_param *p; int trig; } fd_target;

int c_shift(void);
int c_bend_col(int t);                                  /* the pads are played and their left column bends (793) */
int c_bend_rgb(int pad, int rgb[3]);                    /* its lights: 0, not its pad */
/* BEND, the page of a note's shape (ctl_shape.c, docs/M0-AUDIT.md 809) */
int c_nb(void);                                         /* it is in front */
int c_nb_has(int t);                                    /* track t has it: its notes bend, or are pressed at least */
int c_tumble_dev(const fd_dev *d);                      /* TUMBLE's device, with that page or without (ctl_core.c) */
int c_nb_page(const fd_dev *d, int pg);                 /* that page of SEQ's is it (ctl_core.c) */
int c_nb_words(char *out, int cap);                     /* it in words; 0: another view's say it */
int c_nb_pad(int pad, int rgb[3]);                      /* a pad's light; 0: as the layout has it, .. */
int c_nb_dim(int v, int rgb[3]);                        /* .. at half its light while a step is held */
void c_nb_knob(int i, int rgb[3]);
int c_brackish(int t);                          /* track t's instrument is BRACKISH, and with its own pads; its numbers; something thrown by a step is heard; its name as it is said (ctl_brackish.c, 760) */
const char *c_note_name(int t, int pitch, int said, char *out, int cap);      /* a note of that track by name: BRACKISH's lowest are what is done to a tank */
int c_tanks(int t);
const float *c_bk_view(int t);
int c_bk_thrown(int t);
const char *c_bk_title(int t, char *out, int cap);
int c_bk_step(int t, int step);
void c_bk_step_say(int step, int n, float v, char *out, int cap);
int c_radio(int t);                             /* track t's instrument is BAD RECEPTION, and with its own pads; its numbers; a station's name; a kept moment; its name as it is said; its way of borrowing at work (ctl_badrec.c, 808) */
int c_radio_pads(int t);
const float *c_rx_view(int t);
const char *c_rx_station(int t, int k);
int c_rx_columns(void);
int c_rx_scene(int *bar, int *of);                      /* 1: a scene plays for a station and is recorded: which bar of how many */
const char *c_rx_gap(int t, int k, const char **said);
int c_rx_kept(int t, int k, char *num, int cap);
const char *c_rx_title(int t, char *out, int cap);
const char *c_rx_way(int t, char *why, int cap);
int c_clip_has(int t, int c);                   /* 1: that slot holds a clip: something in it, or made and named with nothing in it yet (570) */
int c_clip_full(int t, int c);                  /* 1: a clip with something in it */
int c_ret_page(int bus);                        /* the page of its values a return's effect shows */
int c_target(int enc, fd_target *o);            /* what encoder enc does now; 0: nothing, it is dark */
int c_held_steps(int out[16]);                  /* the steps held down, as steps of the clip */
int c_loop_mode(void);
int c_fad(void);                                /* the mixer of Shift + Step 12 on LEVEL, PAN or a send: the pads are its faders and the steps its mutes and arms; else 0 */
int c_fad_level(int t);
int c_fad_pg(void);
int c_mixbank(void);                            /* a mixer's second bank is up: the returns and the master (34 C) */
int c_mcol(int col, int pg, int *dv, int *id);  /* a mixer column's value on page pg: its device and value; 0 empty */                             /* the page the mixer's pad faders are for: TRACK's, its last touched knob's (223) */                         /* .. on LEVEL: that track's pads show its level, not its meter */
int c_mix_steps(void);                          /* the steps are S1 and S2 under each track's column: there, and in Session Mode */
const char *c_rec_name(int src);                /* what a recording is made from, for the name line, and in words */
const char *c_rec_say(int src);
int c_samp_clip(int pad);                       /* Sampling Mode: the clip a pad records into; -1: a pad with no job */
int c_rec_busy(void);                           /* a recording is waiting for its bar, under way, or ending at the coming bar */
void c_rec_asked(int ok, const char *err);      /* app.c: the recording asked for was begun, or refused in those words */
void c_proj_done(int what, int ok, const char *text);   /* app.c: what was asked of the projects is done (text: the folder), or was not (text: why) */
void c_lib_done(int what, int ok, const char *text, int code);     /* app.c: what was asked of the library is done (text: its name), or was not (text: why; code: the refused
                                                                   command's, core/cmd.h FD_E_*, or 0 when no command failed: a file not read or written) */
void c_report_done(int ok, const char *name);           /* app.c: SAVE REPORT's file was written under that name, or not */
int c_pad_page(int t);                          /* is the page shown the chosen kit pad's own, PAD? */
const char *c_pad_name(int t, int pad);         /* what a kit's pad holds, by name: its sample, or its drum synth's sound */
const char *c_zone_name(int t, int z, char *out, int cap);      /* a ZONES zone's sound, by its file's name */
const char *c_slot_name(int t, int slot);       /* the same of any place of a kit: a pad's own, or one of a pad's further layers */
const char *c_needs(int t, int pad, int brief);  /* the device the project names in track t's instrument's place (pad -1) or a pad's that is not loaded here: "NEEDS MYCELIUM (mycelium.engine v1)"; brief "NEED MYCELIUM"; 0 none */
void c_pad_say(int t, int pad, char *out, int cap);    /* a pad said: what it holds and, when it has several layers, how many and its mode */
int c_lay_page(int t);                          /* is the page shown the chosen kit pad's LAYERS? */
int c_chain(int t, int out[NCHAIN]);            /* the belt's boxes in the order the sound passes them: DV_*, and DV_ADD; how many */
/* the page list (docs/mockups/move-screen 22 to 26): the device a top pad stands for now (-1: none), one marked there
 * among those it goes through; how many pages a device has; a pad's device and page when it is one of the lower three rows */
int c_pl_place(int i);
int c_pl_npage(int t, int dv);
int c_pl_row(void);
int c_sx_strip(void);
int c_sview(void);
int c_map_here(void);                    /* the mapping view is up where it can be worked: Note Mode outside the mixer, or a return's or the master's page (293) */
#define SXB_SEQ 9                              /* a strip's chain: its SEQ's box (243) */
#define SXB_MOD0 10                            /* .. its modulators, 10 + slot (248) */
#define SXB_MODADD 19                          /* .. the + after them */
#define SXB_MACS 20                            /* .. its macros, first, as a track's belt begins with its macros */
int c_sx_first(int s);
int c_sx_pl_n(int s);                          /* the columns of a strip's chain in the page list (248) */
int sxb_mod(int s, int box);                   /* a strip's box that is a modulator: its slot, else -1 (248) */                         /* the position of a strip's first effect (or its + when it has none): where going in lands */
int c_sx_count(int s, int box, int *at);       /* the boxes of its chain that are devices (no +), and box's place among them, 1 on */
int c_tgt_owner(const fd_target *g);                     /* whose macros hold a knob's value: its track, or FD_NT + s for a return's or the master's device (295) */
int c_mm_owner(void);                          /* whose macros and modulators the Capture list maps: the chosen track, or FD_NT + s on a strip's page (248) */
int c_sx_box_at(int s, int p);
int sxb_ok(int s, int box);                    /* a box with pages: an effect, or SEQ */
const fd_dev *sxb_dev(int s, int box);
uint8_t *sxb_pg(int s, int box);
int sxb_dv(int s, int box);                 /* a strip's chain: the box at a place, MIX last (241) */
int c_sx_pos_of(int s, int box);
int c_sx_pl_box(int s, int col);               /* .. in the page list, which has no + */
int c_sx_pl_col(int s, int box);
int c_ssview(void);                            /* Session Mode among the returns: their clips on the first three columns (34 E) */
int c_sv_npage(void);                          /* the strip view's page list: the marked box's pages (MIX has one) */                             /* the returns and the master in place of the tracks, outside a mixer (34 D) */                          /* the strip whose mixer page is up: 0 return A, 1 return B, 2 the master; -1 none (227) */
int c_sx_boxes(int s);                         /* its chain's boxes: MIX, the effects, a + while a place is free */
int c_pl_pinned(void);
int c_mx_rpages(int bus);
int c_mx_strip(void);                          /* the strip marked in the mixer's list, or -1 (227) */
int c_mx_npage(void);                          /* .. its marked effect's pages; 0 on MIX */                      /* the pages a return's effect has that the page list shows: Shift and the wheel's (29) */                         /* the list pinned: the knobs are the page's in front */                             /* which of the eight places the marked device is in */
const char *c_pl_name(int t, int dv, int pg);   /* a page's name as the screen has it (ui.c) */
const fd_dev *c_dev_at(int t, int dv);          /* c_dev, of any device of the track */
const fd_dev *c_dev(int t);                     /* what the wheel stands on in track t's chain (the +: a device with no values) */
int c_dev_off(int t, int dv);                   /* 1: that device of the track is switched off */
int c_tumbling(int t);
int c_arp_front(int t);                         /* 1: the chosen device is an ARP, at its front: its steps on the step buttons */
int c_hs_chord(int t, int sl, hs_chord *c, uint8_t *p, int *np);     /* the chord a HARMONOSCOPE shows, and its pitches (docs/HARMONOSCOPE.md) */
int c_mfx_front(int t, int kind);               /* 1: the chosen device is a MIDI effect of that kind, at its front (CHORALROOT, RAKE, GRIII: docs/DEVICES-PLAN.md 2.4, 2.7, 2.8) */
int c_arp_held(void);                           /* the ARP's step held there, or -1 */
int c_qt_rec(int t);                            /* 1: QUARTET's ARP SEQ page showing with MODE at REC: steps 14 to 16 are REST, TIE and RATCHET (docs/DEVICES-PLAN.md 9.17) */
int c_spm(void);
int c_macs(void);                       /* 1: the wheel is on the chosen track's MACROS, and they are in front */
int c_mac_page(int t, int *n);          /* the page of them shown, 0 or 1; n: how many pages */
int c_mac_holds(int t, int m);          /* 1: macro m holds a value; m -1: any of them does */
int c_steps_own(int t);                 /* 1: the screen in front has the steps in the clip's place */
int c_mac_held(const fd_target *g);     /* the macro that holds a knob's value, or -1 */
int c_pgate(int t);                     /* PULSE GATE's page in front: its slot (its PATTERN on the step buttons), else -1 */
int c_e8(int t);                        /* EQ 8's first page in front: its slot, else -1 */
int c_stut(int t);                      /* STUTTER's page in front: its slot (the pads hold it), else -1 */
int c_stut_held(int pad);               /* 1: that pad is down on STUTTER's page */
void c_e8_text(int t, int sl, int i, char *num, int nn, char *unit, int nu, char *sp, int ns);                        /* SPECTRUM's marker: its bar, or -1 (docs/DEVICES-PLAN.md 10.8) */
int c_qt_seqi(int t);                           /* QUARTET's chosen sequence, 0..11, by its OCT / BANK and SEQUENCE */
int c_ev_own(int t);                            /* EVIL GENIUS on a PAL page whose WAVE is OWN: that modulator (0..2), its steps on the step buttons; else -1 */
extern const char *const C_ARP_KIND[14];                          /* 1: the track's sequencer is TUMBLE: its steps have no job */
int c_step_dead(int t, const fd_clip *c, int s);        /* 1: that step has no job: past a lane's own length, a triplet page's fourth, any step under TUMBLE */
int c_tool_has_amount(int tool);
void c_tool_text(int tool, char *out, int cap); /* the tool and its amount, for the belt's name line: at most ten characters */
const fd_page *c_page(int *count);              /* the device page the encoders show, or 0 */
int c_pad_pitch(int t, int pad);                /* -1: a dead pad */
enum { SPAD_OPEN = -2, SPAD_DOWN = -3, SPAD_UP = -4 };
int c_strum_pad(int t, int pad);                /* STRUM's chord pads: a CHORD value, or SPAD_*; -1 none */
int c_browse_kind(int row);                     /* a row of the sound browser: 0 Back, 1 a folder, 2 a sound; -1 none */
int c_step_on(int t, const fd_clip *c, int s);
fd_clip *c_clip(void);                          /* the lane owner's chosen clip: the chosen track's, or among the strips the strip's (255) */
fd_clip *c_trk_clip(void);                      /* the chosen track's chosen clip, whatever is shown */
void c_lo_refuse(const char *what, const char *why);     /* a gesture with no meaning among the returns, refused in the Move's words */
int c_sx_trig(void);                            /* a strip's Trig page: its SEQ's TRIG (256) */
int c_lo(void);                                 /* the lane owner: the chosen track, or FD_NT + s while a strip's steps are shown (255) */
int c_lo_sel(int lo);                           /* .. its chosen clip */
float c_target_get(const fd_target *g);
float c_target_live(const fd_target *g);
const char *c_dev_say(int t);                  /* the device in front, aloud: a modulator with its slot, "LFO 2" */         /* .. as it is heard now, a modulator's movement in it */
/* A value that does nothing as things stand (docs/M0-AUDIT.md 70): a filter's frequency with no filter chosen, a loop's
 * end with the loop off, an envelope's part in 1-SHOT. 0, or a word or two for the screen; *why (if given): a sentence to say */
const char *c_idle(const fd_target *g, const char **why);
/* FM TONE's RATIO B, which is two values kept and one to the hand: 1 and its words, where g is it */
int c_tone_pair(const fd_target *g, char *num16, char *spoken64);
const char *c_par_label(const fd_target *g);                    /* a value's label on the screen (SCOPE's SHAPE is FEVER DREAM's SCENE) */
int c_verb_classic(const fd_target *g);                 /* a value of a REVERB in CLASSIC (780) */
int c_ev_range(const fd_target *g, float v, char *num16, char *spoken64);    /* EVIL GENIUS: a chord on a pitch, its DEPTH as RANGE */
int c_route_text(const fd_target *g, char *num16, char *spoken64);     /* a route to several places: all of them, M+2+3 (docs/M0-AUDIT.md 137) */
int c_scene_playing(int scene);
enum { AZ_8, AZ_4, AZ_2, AZ_1, AZ_H, AZ_Q, AZ_E, AZ_S, AZ_T, AZ_N };     /* the arranger's zoom: what a pad is, 8 bars to 1/32; AZ_2 the start */
enum { AC_NONE, AC_TEMPO, AC_ZOOM, AC_LANE, AC_BEND, AC_TWO };      /* an arranger card's picture (ui.c) */
extern const char *const AZ_NAME[AZ_N];
#define ARR_NSEL 256
typedef struct { int at, len, clip, idx, row0; uint8_t flags; const char *nm; } arr_vi;     /* an item as the arranger shows it now, what is held applied */
enum { VI_SEL = 1, VI_OWN = 2, VI_GHOST = 4, VI_REC = 8, VI_HELD = 16 };     /* VI_REC: being recorded; clip -1: sound, which has no clip until it ends; VI_HELD: in the hand, drawn in front (802); nm: its clip's name, 0: as its clip has it */
int c_arr_recording(int row, int clip);
int c_arr_items(int row, arr_vi *out, int max);  /* a row's items as they would be: moved, trimmed, a ghost where a moved one was */
int c_arr_copied(int row, int at);              /* that item was copied: it blinks while Copy is held or its paste waits */
int c_arr_cut_step(int i);                      /* step i is a place the held item can be cut: amber */
int c_arr_hold_at(void);                        /* where the held item would start */
int c_arr_holding(void);                        /* an item held past the window */
int c_arr_hold_len(void);                       /* .. how long it would be */
int c_arr_laying(int *row, int *at, int *len, char *nm, int cap);      /* an empty pad held: the clip that would be laid there; 0: none */
/* nothing that changes the timeline covers it (ctl_arrm.c, 802 to 804) */
typedef struct { int at, len; } arr_mk;
int c_arr_plain(void);                          /* the arranger's own view is what the screen shows: a message stands in it as a strip */
int c_arr_words2(char *l, char *r, int cap);    /* what is in the hand, in the two places over the clips: 0 nothing, 1 both, 2 a held clip's */
int c_arr_front(void);                          /* the row the header and the whole line are on */
int c_arr_marked(void);                         /* what was done is still marked */
int c_arr_blink(int row, int at);               /* that item blinks: 1 filled, 0 not; -1 it does not */
int c_arr_flash(int row, int at);               /* .. or did, in front as long as the strip stands */
int c_arr_gone(int row, const arr_mk **g);      /* what is gone of a row, in dots: how many */
double c_arr_slid(int row, int at);             /* an item's way still to go, in sixteenths */
double c_arr_view(void);                        /* the view's left edge as drawn, in 64ths */
int c_arr_dash(int i, int *at);                 /* the dashed lines through the rows; 0: no more */
int c_arr_gap(int *a, int *n);                  /* bars that would go in; */
int c_arr_cutting(int *a, int *n);              /* .. be cut out */
int c_arr_loop(int *a, int *n);                 /* the loop as it would be; 1: on */
int arri_song_list(void);                       /* the song's list is open (Shift + a press, nothing chosen) */
void c_arr_cover(arr_vi *o, int n, int at, int end);     /* items as they are with something laid over them from at to end (len 0: gone) */
int c_arr_would(void);                          /* the timeline is shown as it would be */
int c_rn_words(char *l, char *r, int cap);      /* RENDER's (ctl_arrn.c, 805) */
int c_rn_clip(int *row, int *at, int *len, char *nm, int cap);      /* the clip to come while its track is picked; 0: none */
typedef struct { uint32_t inst; int param, lane, jump; const fd_param *p; char name[12], say[32]; } arr_lane;     /* lane: its number on the timeline, -1 none yet; p: 0 for the mute */
void c_arr_clock(int p16, int tenths, char *out, int cap);       /* a place in the song as minutes and seconds */
int c_arr_laning(void);                         /* the chosen row's lanes are open */
int c_arr_lane(arr_lane *o);                    /* the one shown; 0 none */
float c_arr_lane_at(const arr_lane *l, float p16, int *has);     /* what it holds there, 0..1 of its range */
typedef struct { arr_lane l; int n, at[FD_NAPT]; float v[FD_NAPT]; } arr_lane_view;     /* the one shown and its points in order of time, 0..1 of its range: the last before
                                                 * the pads' bars to the first after */
const arr_lane_view *c_arr_lane_now(void);      /* .. worked out once a frame; */
void c_arr_lane_over(void);                     /* .. the frame is done */
int c_arr_row(void);                            /* the chosen row: 0..7 the chosen track, 8..10 a strip */
int c_oclip(int t);                             /* the item's own clip open on track t in Note Mode, 16 to 79; -1 none */
int c_arr(void);                                /* 1: the arranger has the surface (Session Mode's page, nothing over it) */
int c_arr_pages(void);                          /* 1: Loop held in the arranger: the steps are the whole song, a screenful each */
void c_arr_words(char *out, int cap);           /* the arranger at rest, in words */
int c_arr_step(void);                           /* what a step button is in the arranger, in 64ths (a quarter of a sixteenth) */
int c_arr_songlen(void);                        /* the song's length for the screen's overviews, in sixteenths: whole screens of sixteen bars */
const char *c_arr_name(int row, int idx, char *out, int cap);  /* an item's clip, by name ("OWN CLIP", "CLIP 3" for one with none) */
fd_tline *c_arr_tl(int row);                    /* a row's timeline: 0..7 a track's, 8..10 a strip's */
int c_arr_away(int row);                        /* 1: that row plays its session, not the arrangement */
int c_arr_muted(int row);
int c_arr_plays(int lo, int c);                         /* the arranger, not its session, plays clip c of lane owner lo now (566) */
int c_scene_has(int scene);                     /* the row holds a clip: a track's, a return's or the master's (331) */
void c_ov_item(int i, char *out, int cap);
void fd_page_addr(const char *s);                       /* the host says where its page is served: "name.local:port" */
const char *c_ov_title(void);
int c_shift_live(int i);
int c_shift_open(int i);                        /* 1: that step's shortcut is what is open now: its icon stays lit */
int c_ov_split(int i, char *lab, int lcap, char *val, int vcap);   /* 1: the row is a setting, its name and value apart */
int c_ov_knob(float *v);                        /* 1: knob 1 is the chosen row's value; *v how far along it is, 0..1 */
#define ENC_OCT 64                              /* not a knob: the pads' octave, as c_target's encoder, for its card */
char c_name_ch(int k);                          /* the letter the wheel's place k stands for in a name being written; 0: done */
char c_name_key(int pad, int shift);            /* a name being written: the character a pad types (shift: with Shift held); 0: a pad with no job */
int c_name_at(char ch);                         /* that character's place among the wheel's letters */
#define NAME_NCH 38                             /* how many letters the wheel has for a name: A to Z, 0 to 9, a dash, a space */
int c_laning(int t);                            /* 1: a kit under the LANES sequencer */
int c_step_semis(int t, const fd_clip *c, int s, int pad);    /* a kit: how far off its pitch that pad plays on that step */
int c_ov_battery(int row);                      /* 1: the settings' BATTERY, its percentage known: the cable is drawn beside it (801) */
int c_ov_cur(int row);                          /* a list's row: CUR_*, what a click on it does */
int c_lay_at(int row);
int c_more_pack(void);                          /* the host's further settings as one number for the settings file */
void c_more_set(int packed);                    /* .. and taken from it; under 0: as a new host has them */
void c_grab_done(int ok, int bars, const char *err);    /* app.c: the Grab asked for was done, with so many bars, or refused in those words */
int c_map_amount(int enc, float *amt);          /* the mapping view: 1 when that knob's value can follow the source chosen; *amt how far it does, -1 to 1 */
void c_map_title(char *out, int cap);           /* .. and the source chosen, for the title */
extern const uint8_t FD_PROJ_RGB[16][3];        /* a project's colours, for a light */
extern const char *const FD_PROJ_COL[16];
int c_trow_colour(int i);                        /* row i of the open list is a track's COLOUR (549) */
const char *c_track_colour_said(int t, char *out, int cap);
int c_padfn_pack(void);                         /* how the pads answer the hand, as one number for the settings file */
void c_padfn_set(int packed);                          /* the pad layouts' list: the layout a row is */

/* core/icons.c: a parameter's icon in any box, and on the knob card */
void fd_icon(gfx *s, int kind, int x, int y, int w, int h, float v, float raw, float ph, int track);
void fd_icon_big(gfx *s, int kind, float v, float raw, float ph, int track);
void fd_icon_env(int part, float v);            /* before an envelope's icon is drawn: one of its four parts as the device has it, 0..1; part under 0: none said */

/* core/fm1.c, the FM-1 control surface: a command and a device's value as the controls give them, and the macros */
int c_fm1_cmd(int op, int t, int c, int a, int b, int d, float v);
void c_fm1_ev(int on, int knob);                /* an FM-1 event begun (1, knob its knob or -1) and ended (0): one gesture, as one of c_midi (477) */
int c_fm1_hush(void);                           /* 1: a REC_BUSY refusal said in this event, the rest of its words held back (477) */
int c_fm1_param(int t, int dv, int id, float v);
void c_fm1_macros(void);
void c_nb_draw(gfx *s);                                 /* BEND, the page (ctl_shape.c, 809), .. */
int c_nb_card(gfx *s);                                  /* .. and a knob of it touched: C.pop_enc's card. 0: no knob of its */
int c_fm1_dev_pic(gfx *s, int t, int dv);
int c_fm1_sx_pic(gfx *s, int st, int box);       /* a return's or the master's effect's whole picture, box its box (1..its effects), as the Move draws it on its page (EQ 8, SCOPE, SPECTRUM; ui.c; Y7); 0: none */
int c_fm1_view_pic(uint8_t *bits, int n, int t, int dv);   /* SCOPE's, SPECTRUM's picture at the FM-1's size, n by n dots of 0 and 1 (the VIEW; ui.c); 0: none */       /* a device's whole picture as the Move draws it at rest (EQ 8, SCOPE, SPECTRUM; ui.c); 0: none */
void c_fm1_dev_paste(int dv);                   /* the device copied, pasted at device dv (core/fm1.c: F1 + a black key) */
void c_fm1_panic(void);
void c_fm1_sx_choose(int s);                    /* the FM-1's PRESETS among the returns: return A, B or the master chosen, as the Move's track buttons there (379) */
int c_fm1_browse(int tab, int s);               /* the FM-1's BROWSE tab: 0 SYNTHS, 1 KITS, 2 FX, 3 MIDI FX, 4 PRESETS, the Move's own list opened; s >= 0 among the returns: FX the return's (378) */
int c_fm1_dev_list(int dv, int presets);        /* the Move's list of what can replace device dv (0), or its presets (1), opened; 0: none */
void c_fm1_note_mode(int keep);                 /* the Move to Note Mode with no click: keep 1 whose view it is (F8, 377); 0 the chosen track's, from a tracks' mixer page (the FM-1's white key there, Y6) */
void c_fm1_dev_power(int dv);                   /* the chosen track's device dv switched off, or on again (the FM-1: its black key held, K4) */                         /* every track's notes end now (the FM-1's F3) */
void c_fm1_sx_paste(int s, int box);            /* the device copied, pasted on strip s's box (core/fm1.c: F1 + a black key among the returns, Y2) */
void c_fm1_sx_power(int s, int box);            /* strip s's effect or modulator switched off, or on again (a black key held, K4) */
int c_fm1_sx_list(int s, int box, int presets); /* what can replace strip s's effect (0), or its presets (1), opened; 0: none */
void c_fm1_cr_key(int t, int sl, int i, int down);  /* CHORALROOT's chord key i (0 DIM .. 3 SUS, 4 6 .. 7 9) on track t's MIDI effect sl */

#endif
