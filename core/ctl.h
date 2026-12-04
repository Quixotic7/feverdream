/* The focus record (docs/ARCHITECTURE.md 6): where the player is and what is held. The control layer writes it; the
 * screen, the lights and the words are functions of it and the model. */
#ifndef FD_CTL_H
#define FD_CTL_H

#include "core.h"

typedef struct { uint8_t down, held, used; uint32_t t; } btn;

enum { MODE_NOTE, MODE_SESSION };
enum { OV_NONE, OV_SETUP, OV_TEMPO, OV_BROWSE, OV_TYPE, OV_FX, OV_FXOPT, OV_RET, OV_SEQ, OV_TOOLS, OV_SRC, OV_SHEET, OV_LIB, OV_PROJ, OV_LAYOUT, OV_ENGINE, OV_PTOOLS, OV_PADFN, OV_PMENU, OV_NAME, OV_ADDI, OV_TRACK, OV_TRKTO, OV_MACRO };
/* what a click on a list's row does, which the cursor at its left shows (docs/M0-AUDIT.md 89) */
enum { CUR_BACK, CUR_OPEN, CUR_NEW, CUR_USE, CUR_DO, CUR_CHOICE, CUR_VALUE, CUR_SOUND };
/* what the controls ask of app.c about the person's own presets and kits, which are files (docs/M0-AUDIT.md 44) */
enum { LIB_NONE, LIB_SAVE_PRESET, LIB_LOAD_PRESET, LIB_SAVE_KIT, LIB_LOAD_KIT, LIB_FORGET_PRESET, LIB_FORGET_KIT };
/* .. and about the projects, which are folders (docs/M0-AUDIT.md 45) */
enum { PROJ_NONE, PROJ_OPEN, PROJ_NEW, PROJ_COPY, PROJ_FORGET, PROJ_SAVE, PROJ_INCR, PROJ_SAVEAS, PROJ_RENAME };
/* the Tools belt (Shift + Step 13): what the engine's step tools do to the clip's loop (cmd.def, STEP_TOOL) */
enum { TOOL_EUCLID, TOOL_ROTATE, TOOL_SHIFT, TOOL_REVERSE, TOOL_INVERT, TOOL_DENSITY, TOOL_QUANT, TOOL_N };
extern const char *const TOOL_NAME[TOOL_N];
/* a lane's own values, shown as the last page of a kit's LANES sequencer: ids past the sequencer's own */
enum { LN_LEN = SQ_NP, LN_SPEED, LN_DIR, LN_NP };
/* on the belt, beside the DV_* that are devices: the + after a track's effects, where one more can go */
#define DV_ADD DV_ALL
#define DV_ROUTE (DV_ALL + 2)           /* a knob's target only: one of the track's routes (docs/M0-AUDIT.md 47) */
#define DV_MACRO (DV_ALL + 3)           /* a knob's target only: one of a kit's macros (docs/M0-AUDIT.md 99) */
#define DV_STRIP (DV_ALL + 1)           /* a knob's target only: the chosen kit pad's routing (its sends, its way in, its choke group) */
#define NCHAIN (FD_NINS + 4)            /* the most boxes a track's belt has: SEQ, the sound, its effects, the +, MIX */
enum { POP_NONE, POP_ENC, POP_TEXT, POP_LOOP, POP_LAYER, POP_CLIP };    /* POP_CLIP: the track's clips, for a moment after one is chosen in Note Mode (docs/M0-AUDIT.md 98) */
    /* POP_LAYER: the chosen pad's layers, for a moment after a press among them (docs/M0-AUDIT.md 82) */
/* Session Mode's belt, and the mixer's: the clips, the chosen track's strip, a value of every track (its level, its pan,
 * what it sends to return A and to return B), then the two returns' effects and the master, which are the project's */
enum { SP_CLIP, SP_TRACK, SP_LEVEL, SP_PAN, SP_SA, SP_SB, SP_RA, SP_RB, SP_MASTER, SP_N };
extern const char *const SP_NAME[SP_N];
#define NBROWSE 400

typedef struct { uint8_t n, nl, has; fd_note note[FD_CHORD]; fd_trig trig; fd_lock lock[8]; int8_t off; } cb_step;

typedef struct {
    uint32_t now;
    int mode, trk, bank;
    int dev[FD_NT], indev[FD_NT], page[FD_NT][DV_ALL + 1], spage[FD_NT];
    int ghost;                          /* the page shown was reached with Right, past the clip's end */
    btn shift, toggle, copy, del, mute, loop, back, undo, play, plus, minus, left, right, jogc, rec;
    btn trkb[4], step[16];
    int8_t padpitch[32];                /* what each pad is sounding, -1: nothing */
    uint8_t padtrk[32];
    int8_t padlay[32];                  /* a pad that is playing a layer alone: that layer's kit pad + 1, 0: none */
    int shift_latch, loop_latch, mixer;
    uint32_t shift_up, plus_rep, minus_rep;
    int trig_view, trig_ret_dev, trig_ret_in;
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
    uint32_t pflash_until, tpop_until;                  /* the page flash under a touched knob; the track popup */
    int tpop_trk;
    float belt_off, sbelt_off;
    int ov, ov_sel, ov_n;
    int tool_amt[TOOL_N];               /* the Tools belt: each tool's amount, as its knob left it */
    float tbelt_off;
    int fx_at;                          /* the list of effects: the place the chosen one goes to in the chain; -1: a new one, at the end */
    uint8_t fx_kind[48];                /* .. and the kinds it lists, in the registry's order */
    int scene_top, spg;
    uint8_t rpg[2];                     /* a return that holds an effect of the chains': the page of its values the knobs have (docs/M0-AUDIT.md 111) */
    /* the clipboards */
    cb_step cb[16];
    int cb_n, cb_hold, cb_cut, cb_armed, cb_trk, cb_clip;
    uint32_t cb_mark[8];                /* the steps marked as copied, a bit a step */
    int ccb_has, ccb_t, ccb_c;
    int pcb_has;
    /* the last notes: what a click on an empty step enters */
    uint8_t last[FD_NT][FD_CHORD], lastv[FD_NT][FD_CHORD], nlast[FD_NT], chording[FD_NT];
    /* a name being written with the wheel (OV_NAME, docs/M0-AUDIT.md 92): its letters so far, the one under the wheel
     * (0: done), and what it is for (a PROJ_*) */
    char nm[12];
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
    int last_page_click, last_pad_click, last_trk_click, last_step_click;
    uint32_t t_page_click, t_pad_click, t_trk_click, t_step_click;
    int leave, edit_open;
    int load_all;                       /* asked of app.c, which may touch files: a track's sounds read again; one more than the track */
    /* keeping (docs/DESIGN.md 6.8, docs/M0-AUDIT.md 44) */
    /* What the Move's controls were missing (docs/M0-AUDIT.md 99) */
    int grab, grab_ask, grab_t, grab_bars, grab_place;  /* Grab is armed; asked of app.c: one more than the place; its track; how many bars */
    int set_grab, set_count, set_clock, set_recq, set_metro;  /* the host's own settings: how many bars Grab takes (0 to 3: 1, 2, 4, 8); notes recorded put on their steps; the metronome's level, 0 to 2 */
    int tcb;                            /* a track copied with Copy and its button: one more than it; 0 none */
    uint8_t trow[8];                    /* the track's list: what each row is, TR_* */
    int mapv, map_src[3];               /* the knobs set how far the page's values follow a source: 1 a random one, 2 the hand, 3 a macro; and the source chosen of each */
    int macv, mac_bank;                 /* the knobs are a kit's macros; which eight of them */
    int kit_prev, kit_row, lib_prev;    /* the kits' list: the kit under the wheel is on the pads, to be played before it is kept (its row); the load asked for is such a one */
    uint32_t lib_land;                  /* .. and when the wheel has rested long enough for it */
    int ov_col;                         /* the colour of the project under the wheel in the projects' list */
    uint8_t sheet[10];                   /* what a device's sheet lists, SH_* */
    int lib_kit, lib_place;             /* the list shown: kits, or presets; and the place a preset goes to: under 0 the instrument, else the effect there */
    int lib_tone;                       /* .. the presets listed are FM TONE's: after the person's own (lib_mine of them) come FIZZ's factory sounds (docs/M0-AUDIT.md 102) */
    int lib_mine;                       /* .. of the kits listed, how many are the person's own: the rows after them are the Move's (docs/M0-AUDIT.md 64) */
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
    int rec_pad;                        /* the pad that began the recording, while it is still down; -1 */
    int rec_slot;                       /* asked of app.c with rec_ask: a kit's pad to record into; -1: an audio track's clip */
    uint32_t rec_pad_t, howl_until;     /* when that pad went down; until when a second press lets the input be heard beside the speaker */
    char browse[NBROWSE][160];
    int nbrowse;
    /* the sound browser (docs/M0-AUDIT.md 62). Where it is: place -1 the top, 0 the starter sounds, 1 the person's own
     * samples, 2 the Move's library, and rel the folder inside that; what kind each row is (BR_*); the pad or sampler
     * it loads onto (slot -1: an audio track, loaded only by a press) and what that held when the browser opened;
     * the row whose sound the pad holds now; and the times things are due: land, the wheel came to rest on a sound;
     * strike, the sound is to be heard once (the clock stopped); off, that note ends; moved, the list last moved */
    struct { int place, t, slot, changed, loaded, dir, multi; char rel[400], was[160]; uint8_t kind[NBROWSE]; int8_t root[3];       /* (multi: it lists instruments for MULTI, and loads one only at a press) */
             uint32_t land, strike, off, moved; int note_t, note_p, struck; } br;
    uint32_t tap[4];
    int ntap;
} fd_ctl;

extern fd_ctl C;

typedef struct { int track, dv; const fd_dev *d; const fd_param *p; int trig; } fd_target;

int c_shift(void);
int c_clip_has(int t, int c);                   /* 1: that slot holds a clip with something in it */
int c_ret_page(int bus);                        /* the page of its values a return's effect shows */
int c_target(int enc, fd_target *o);            /* what encoder enc does now; 0: nothing, it is dark */
int c_held_steps(int out[16]);                  /* the steps held down, as steps of the clip */
int c_loop_mode(void);
extern const char *const REC_NAME[RS_N];        /* what a recording is made from, for the name line */
int c_samp_clip(int pad);                       /* Sampling Mode: the clip a pad records into; -1: a pad with no job */
int c_rec_busy(void);                           /* a recording is waiting for its bar, under way, or ending at the coming bar */
void c_rec_asked(int ok, const char *err);      /* app.c: the recording asked for was begun, or refused in those words */
void c_proj_done(int what, int ok, const char *text);   /* app.c: what was asked of the projects is done (text: the folder), or was not (text: why) */
void c_lib_done(int what, int ok, const char *text);    /* app.c: what was asked of the library is done (text: its name), or was not (text: why) */
int c_pad_page(int t);                          /* is the page shown the chosen kit pad's own, PAD? */
const char *c_pad_name(int t, int pad);         /* what a kit's pad holds, by name: its sample, or its drum synth's sound */
const char *c_slot_name(int t, int slot);       /* the same of any place of a kit: a pad's own, or one of a pad's further layers */
void c_pad_say(int t, int pad, char *out, int cap);    /* a pad said: what it holds and, when it has several layers, how many and its mode */
int c_lay_page(int t);                          /* is the page shown the chosen kit pad's LAYERS? */
int c_chain(int t, int out[NCHAIN]);            /* the belt's boxes in the order the sound passes them: DV_*, and DV_ADD; how many */
const fd_dev *c_dev(int t);                     /* what the wheel stands on in track t's chain (the +: a device with no values) */
int c_dev_off(int t, int dv);                   /* 1: that device of the track is switched off */
int c_tumbling(int t);                          /* 1: the track's sequencer is TUMBLE: its steps have no job */
int c_step_dead(int t, const fd_clip *c, int s);        /* 1: that step has no job: past a lane's own length, a triplet page's fourth, any step under TUMBLE */
int c_tool_has_amount(int tool);
void c_tool_text(int tool, char *out, int cap); /* the tool and its amount, for the belt's name line: at most ten characters */
const fd_page *c_page(int *count);              /* the device page the encoders show, or 0 */
int c_pad_pitch(int t, int pad);                /* -1: a dead pad */
int c_browse_kind(int row);                     /* a row of the sound browser: 0 Back, 1 a folder, 2 a sound; -1 none */
int c_step_on(int t, const fd_clip *c, int s);
fd_clip *c_clip(void);
float c_target_get(const fd_target *g);
/* A value that does nothing as things stand (docs/M0-AUDIT.md 70): a filter's frequency with no filter chosen, a loop's
 * end with the loop off, an envelope's part in 1-SHOT. 0, or a word or two for the screen; *why (if given): a sentence to say */
const char *c_idle(const fd_target *g, const char **why);
/* FM TONE's RATIO B, which is two values kept and one to the hand: 1 and its words, where g is it */
int c_tone_pair(const fd_target *g, char *num16, char *spoken64);
int c_scene_playing(int scene);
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
int c_ov_cur(int row);                          /* a list's row: CUR_*, what a click on it does */
int c_lay_at(int row);
int c_more_pack(void);                          /* the host's further settings as one number for the settings file */
void c_more_set(int packed);                    /* .. and taken from it; under 0: as a new host has them */
void c_grab_done(int ok, int bars, const char *err);    /* app.c: the Grab asked for was done, with so many bars, or refused in those words */
int c_map_amount(int enc, float *amt);          /* the mapping view: 1 when that knob's value can follow the source chosen; *amt how far it does, -1 to 1 */
void c_map_title(char *out, int cap);           /* .. and the source chosen, for the title */
extern const uint8_t FD_PROJ_RGB[16][3];        /* a project's colours, for a light */
extern const char *const FD_PROJ_COL[16];
int c_padfn_pack(void);                         /* how the pads answer the hand, as one number for the settings file */
void c_padfn_set(int packed);                          /* the pad layouts' list: the layout a row is */

/* core/icons.c: a parameter's icon in any box, and on the knob card */
void fd_icon(gfx *s, int kind, int x, int y, int w, int h, float v, float raw, float ph, int track);
void fd_icon_big(gfx *s, int kind, float v, float raw, float ph, int track);
void fd_icon_env(int part, float v);            /* before an envelope's icon is drawn: one of its four parts as the device has it, 0..1; part under 0: none said */

#endif
