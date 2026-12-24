/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* The control layer's parts (core/ctl_*.c, docs/ARCHITECTURE.md 6) and what they share: the names, types and
 * numbers more than one part uses, each moved here from the part it was in, and the variables and functions one part
 * keeps and others use. A name one part alone uses stays static in it */
#ifndef FD_CTL_INT_H
#define FD_CTL_INT_H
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

/* ctl_core.c */
#define say(...) (g_hush ? (void)0 : (say)(__VA_ARGS__))
enum { ADDI_KIT = 200, ADDI_SMP, ADDI_AUDIO };          /* in the list of what an empty track can be given, beside the synths' own numbers */
#define LO_STRIP() (c_lo() >= FD_NT)                  /* a strip's steps are shown: no track's device front takes them (255) */
#define KP FD_NSYNV        /* (past every value a pad's device may have: an instrument from outside has up to 128, device.h) */
enum { ZP = 60, ZPG = ZP + ZF_N, ZP_END = ZPG + ZG_N };
enum { SHP = 80, SHP_KEEP = SHP + ST_NS, SHP_END };
enum { CRB = 64, CRB_N = 6 };
enum { RT = 40, RT_OUT = RT, RT_NOTES, RT_MOUT, RT_MIN, RT_IN, RT_FROM, RT_MON, RT_N = 7 };     /* RT_FROM, RT_MON: where its input comes from and when it is heard (docs/M0-AUDIT.md 126); RT_IN is the older one knob for both, on no page now */
enum { BR_BACK, BR_DIR, BR_SOUND };                     /* a row of the sound browser (below) */

/* ctl_steps.c */
enum { RM_KNOBS, RM_SONG, RM_QUANT, RM_COUNT, RM_TRACKS, RM_N };      /* (TRACKS: who plays the arrangement, and all of them back to it: 599) */       /* RECORD, Shift + Record (docs/BETA19-SPEC.md 6): where knob moves go, and two of the settings' own rows */
int recm_row(int row);                                  /* .. a row's place among the settings' rows, -1 KNOBS INTO */
int recm_get(int row);
int recm_n(int row);
void recm_put(int row, int v);
void recm_say(int row);
enum { ST_SPEECH, ST_BATTERY, ST_SOUND, ST_METRO, ST_RECQ, ST_GRAB, ST_COUNT, ST_CLOCK, ST_FM1, ST_WHEEL, ST_PAGE, ST_REPORT, ST_ABOUT, ST_BETA, ST_EXIT, ST_N };
enum { TR_NAME, TR_COPY, TR_WIPE, TR_REMOVE, TR_ADD, TR_PRESETS, TR_LOADR, TR_SAVER, TR_SAVEFX, TR_COLOUR, TR_N };
#define NM_MACRO 101                                    /* .. and the kit's macro turned last (docs/M0-AUDIT.md 100) */
#define NM_CLIP 102                                     /* .. an arranger item's clip (622) */
#define NM_TRACK 100                                    /* what a name being written is for, beside the PROJ_*: the chosen track */

/* ctl_lists.c */
enum { SH_SRC, SH_LOADP, SH_SAVEP, SH_LOADK, SH_SAVEK, SH_LOADC, SH_SAVEC, SH_SAVEF, SH_MACROS, SH_RND, SH_EXP, SH_MAC, SH_COPY, SH_PASTE, SH_ZADD, SH_ZDEL, SH_KEEP, SH_STN, SH_N };
enum { PT_BAKE, PT_BAKENEW, PT_TRIM, PT_NORM, PT_N };
enum { MO_REPLACE, MO_POWER, MO_REMOVE, MO_LOADP, MO_SAVEP, MO_COPY, MO_PASTE, MO_MACMAP, MO_RND, MO_EXP, MO_MACROS, MO_CLEAR };     /* (RANDOM, HAND MAP, MACROS: the track's, from any device on it: docs/DEVICES-PLAN.md 9.2) */
enum { MD_MAP, MD_MAPS, MD_REPLACE, MD_POWER, MD_REMOVE, MD_COPY, MD_PASTE, MD_N };

/* ctl_session.c */
typedef struct { uint8_t down, began, dead, spg, press[4]; int into; uint32_t at[4], t, wait; } fader;       /* down: its pads held, a bit a pad from the bottom; at: when each went down; dead: refused, until let go; into: where its step of undo is: the clip its locks are recorded in, else the track (-1) */

/* the variables one part keeps and others use */
extern int g_ev, g_hush, g_enc_now;                     /* ctl_core.c */
extern const char *const RET_NAME[3];
extern const char *const ARP_SAY[14];
extern fd_reply R;
extern const char *g_keep;
extern int g_keep_once;
extern int g_heldby, g_heldby_t;
extern const char *const GRAB_NAME[4], *const METRO_NAME[3];     /* ctl_steps.c */
extern const char *const COUNT_NAME[3];
extern const char *const TR_ROW[TR_N];
void trow_colour_turn(int n, int wrap);                 /* the COLOUR row of a track's list (549) */
extern const char *const SEQ_NAME[SQ_N];                /* ctl_lists.c */
extern const char *const PT_NAME[PT_N];
extern int g_baking;
extern const int8_t TOOL_LO[TOOL_N], TOOL_HI[TOOL_N], TOOL_DEF[TOOL_N];     /* ctl_tools.c */
extern btn g_ms[16];                                    /* ctl_session.c */
extern fader g_fad[FD_NT];
extern uint32_t g_pg_dn[16];                            /* ctl_sampling.c */

/* ctl_core.c */
fd_track *T(void);
const fd_track *LT(void);
const char *c_lo_on(void);
const char *addi_name(int e);
const fd_dev *place_dev(int place);
void qt_rec_key(int t, int a);
int laning(int t);
const char *zone_note(int n);
float zone_get(int t, int id);
int is_zones(int t);
int crp_slot(int id);
int crp_get(int t, int id);
int shape_chord(int t);
float shape_get(int t, int id);
int zone_key_of_name(const char *path);
float route_get(int t, int id);
void route_ports(int t, int id, int v, int *a, int *b, int *make, float *n);
const char *dev_say_at(int t, int dv);
void chain_fix(void);
int clampi(int v, int lo, int hi);
float clampf(float v, float lo, float hi);
void sel_sync(void);
void toast(const char *a, const char *b);
void msg(const char *a, const char *b);
void lo_refuse(const char *what, const char *why);
void shown(const char *what, int n, const char *did);
void pop_text(const char *label, const char *num, const char *unit, float v);
void cb_unarm(void);
void keep(const char *what);
void keep_once(const char *what);
int cmdq(int op, int t, int c, int dv, int a, int b, int d, float v, const void *blob, int nblob);
const char *c_mac_said(int t, int m, char *out, int cap);
void refused(void);
int clipx(int op, int t, int c, int a, int b, int d, float v);
int clip(int op, int a, int b, int d, float v);
int shape_set(int t, int id, int v);
int cmd(int op, int t, int c, int a, int b, int d, float v);
int sx_fx(int s, int op, int pl, float v);
int param(int t, int dv, int id, float v, int step);
int dbl(int *last, uint32_t *t, int i);
int held_page(void);
void use_held(void);
const fd_dev *sx_mac_dev(int s);
uint32_t sx_inst(int s, int dv);

/* ctl_brackish.c */
void bk_do(int act);
float c_bk_val(int t, int id);
const char *c_bk_idle(int t, int id, const char **why);
int bk_press(void);
void bk_turned(void);
void bk_let_go(void);
void bk_tick(void);
int bk_front(int pad);
int bk_touch_say(void);
/* ctl_badrec.c */
void rx_hand(int act, int pad);
float c_rx_val(int t, int id);
const char *c_rx_idle(int t, int id, const char **why);
const char *c_rx_note(int pitch, int said, char *out, int cap);
int rx_touch_say(void);
int rx_how_say(const fd_target *g, const char *sp);
int rx_pad_down(int pad);
int rx_pad_up(int pad);
void rx_tick(void);
enum { RXL_BARS, RXL_SOUND, RXL_SCENE, RXL_TRACK, RXL_N };      /* a station's list (OV_STN) */
void rx_choose(int k);
void rx_list_say(void);
void rx_list_do(int row);
const char *rx_list_name(int row);
void rx_list_title(char *out, int cap);
int rx_list_cur(int row);
int rx_list_back(void);                                 /* the scenes: back to the station's list. 0: they are not open */
int rx_busy(void);                                      /* 1: a scene plays for a station (808): every other control waits, as for a render */
void rx_scene_back(void);                               /* Back or Play: it is called off */
void rx_scene_asked(int ok, const char *err);
void press(btn *b);

/* ctl_shape.c */
void nb_open(void);
void nb_all(void);
void nb_look(void);
void nb_touch(int d, int on);
void nb_turn(int d, int clicks);
int nb_pad(int st, int pitch);
void nb_added(int st, int pitch);
/* ctl_bend.c */
const char *c_bend_idle(int t, int id, const char **why);
int c_bend_target(int i, fd_target *o);
void lay_seen(void);
void lay_back(void);
void lay_keep(void);
void bc_tick(void);
int bc_down(int pad);
int bc_up(int pad);
int bc_press(int pad, int v);

/* ctl_steps.c */
int kit_pitch(void);
void grow(int s);
void set_last(const fd_clip *c, int s);
void step_semis(int s, int pad, int semis);
void last_default(void);
void ctl_step_fill(int s, const uint8_t *pitch, const uint8_t *vel, int n);
void step_unfill(int s);
void trig_set(int s, int id, int v);
void edit_steps(const int *hs, int nh, int what, int d);
void cb_take(const fd_clip *c, int s, cb_step *o);
void cb_put(int s, const cb_step *o);
void cb_paste(int s);
void marks_clear(void);
void step_copy(int s);
void step_delete(int s);
int g_owner(const fd_target *g);
void map_src_name(int layer, int src, char *out, int cap);
void map_enter(int layer);
void map_next(int d);
void map_turn(int i, int d);
void map_drop(int i);
void mac_count(int n);
void mac_enter(void);
int setup_do(int row);
int setup_read(int row);
int setup_n(int row);
int setup_get(int row);
void setup_say(int row);
void setup_put(int row, int v);
int fx_count(int t);
int trkto_at(int row);
int rt_on(int row);

/* ctl_lists.c */
int seq_at(int i);
void proj_show(const char *folder, char *out, int cap);
int pf_vel(int v);
void padfn_say(int row);
const char *mod_name(int slot);
const fd_map *mm_at(int row);
void map_where(int t, const fd_map *m, char *out, int cap, char *sp, int scap);
int pt_get(int id);
int pt_plugged(int k);
int pt_depth(int k);
void pt_stage(int st, int sel);
void pt_say_cable(int k);
void ov_say(void);
int br_path(int row, char *out, int cap);
void br_say(void);
void zone_remove(void);
int br_load(int row);
void br_enter(int row);
int br_up(void);
void br_back(void);
void br_moved(int d);
void br_target(int slot);
void br_tick(void);
void sx_target_sweep(void);
void trk_lists(void);
void view_reset(void);
void ov_open(int ov);

/* ctl_tools.c */
int tools_sound(void);
void slice_to_kit(int n, int to);
void tool_apply(int tool);
void device_power(int dv);
void mod_remove(int slot);
void fx_remove(int slot);
void mfx_remove(int slot);
int fxo_kind(void);
int fxopt_n(void);
void e8sw_text(int row, char *out, int cap);
void e8sw_step(int row, int n);
void dev_copy(int place);
void sx_dev_copy(int s, int pl);
void sx_dev_paste(int s, int pl);
void dev_paste(int place);
void lib_open(int kit, int place);
void lib_open_fx(int t);
void lib_save_fx(int t);
void lib_save(int kit, int place);
void name_say(void);
void name_letter(int d);
void name_type(char ch);
void name_delete(void);
void name_made(int d);
void name_done(void);
void name_side(int d);
void rt_set(int row, int on);

/* ctl_pages.c */
void pl_close(void);
void pl_go(void);
void pl_pad(int pad);
void pl_turn(int d);
void pl_tick(void);
void ov_press(void);
void loop_show(void);
void loop_pop(void);
void loop_trim(void);
void page_show(int p);
void loop_step_down(int i);
void loop_step_up(int i);
void lane_put_k(int which, int v, int once);
void loop_pad(int pad);
void note_step_down(int i);
void note_step_up(int i);

/* ctl_session.c */
void shift_step(int i);
void track_select(int t);
void track_mute(int t, int solo);
void pad_mute(int t, int slot, int solo);
void level_pop(int t, int d);
int held_sx(void);
int held_track(void);
void mix_choose(int t);
void fad_down(int pad);
int fad_up(int pad);
void fad_tick(void);
int c_cols_sx(void);
void mix_step_down(int i);
int mix_step_up(int i);
void session_pad(int pad, int vel);
void session_pad_up(int pad);
void session_track_btn(int row);

/* ctl_sampling.c */
void rec_end(void);
void sampling_leave(void);
void sampling_toggle(void);
void sampling_pad(int pad);
void sampling_pad_up(int pad);
void sampling_turn(int d);
void sampling_hear(void);
void rec_watch(void);
void grab_leave(void);
void grab_toggle(void);
void grab_go(int place);
void grab_pad(int pad);
void grab_turn(int d);
int e8_here(int *t, int *sl);
void stut_pad(int t, int sl, int pad);
int stut_pad_up(int pad);
void pg_step_down(int i);
void pg_step_up(int i);
void e8_card(int t, int sl, int i);
void enc_turn(int i, int d);
void volume_turn(int d);
int slice_held(void);
void slice_line(int sl, int d);
void arp_say_step(int i);
void arp_edit(int what, int d);
void ev_own_say(int t, int k, int i);
void ev_own_edit(int what, int d);
void cr_key(int t, int sl, int i, int down);
void rake_push(int d);
void rake_stop(void);
void gr_say(int t, int sl);
void gr_mute(void);

/* ctl_strips.c */
int sx_chain(int s, uint8_t *bx, int plist);
const char *sx_name(int s);
void sx_page_say(int s);
void wheel_turn(int d);
void wheel_press(void);
void back_click(void);
void home(void);
int lo_has(int lo, int c);
int lo_clip(int lo);
int lo_plays(int lo, int c);
void c_snd_lay(int t, int c, int place, const char *name);      /* the sound in a place, into clip c at its own length, once it has been read (588); name 0: said already */
void snd_tick(void);
void rec_hand_off(int knob);
int c_fad_any(void);
int c_on_session(void);                         /* how many tracks, returns and the master play their session, not the arrangement (599) */
int c_rec_new(void);                            /* REC_CLIP into the chosen track's chosen slot, said and shown (576) */
int c_rec_takes(int t);
void arrows(int d);
void plus_minus(int d);

/* ctl_pads.c */
void strum_say(int t);
void pad_down(int pad, int vel);
void pad_press(int pad, int v);
void pad_up(int pad);

/* ctl_buttons.c */
void press(btn *b);

/* ctl_arr.c: the arranger on the Move (M0-AUDIT 620) */

void arr_tick(void);
void arri_chosen_say(char *out, int cap);
void arr_choose(int row);                               /* a row chosen: a track's is the chosen track, everywhere (650) */
void oc_open(int t, int c);                             /* an item's own clip opened in Note Mode; let go by oc_none, or by oc_watch when it is not what is in hand */
void oc_none(void);
void oc_watch(void);
void arr_from_note(void);
void arr_enter(void);
void arr_out(void);
void arr_shortcut(void);
void arr_to_note(void);
int arr_back(void);
void arr_wheel(int d);
void arr_arrows(int d);
void arr_plus_minus(int d);
void arr_track_btn(int i, int down);
int arr_held_row(void);
int arr_knob_touch(int i, int on);
int arr_knob(int i, int d);
void arr_loop(int down);
void arr_pad(int pad, int vel);
void arr_pad_up(int pad);
void arr_step(int i);
void arr_step_up(int i);
/* ctl_arri.c: the arranger's items (622) */
void arri_pad(int pad);
void arri_pad_up(int pad);
void arri_tick(void);
int arri_wheel(int d);
int arri_rows(int d);
int arri_arrows(int d);
int arri_step(int i);
int arri_press(void);
int arri_back(void);
void arri_copy_up(void);
int arri_knob_touch(int i, int on);
int arri_knob(int i, int d);
void arri_notes(int row, int at);
int arri_list_n(void);
void arri_list_item(int i, char *out, int cap);
void arri_list_press(void);
int arri_shift_step(int i);
void arri_none(void);                                   /* nothing chosen */
/* ctl_arrm.c: what was done to the timeline, shown on it; a step held for bars, and for a paste (802 to 804) */
void arr_strip(const char *what, const char *who);      /* what was done, and to which clip or where */
void arr_bars_say(int a, int n, char *out, int cap);    /* "bar 9", "bars 17 to 24" */
void arr_two(const char *what, const char *who);        /* a value in the hand, in the same two places */
void arr_spot(int p16, char *out, int cap);             /* BAR 35.3 */
void arr_view_moved(void);                              /* (ctl_arr.c) the view was moved: it follows the playhead only where that is on it */
void arr_glide(int at);
void arr_follow(int at16, int len16, int d);            /* the view goes with what is in the hand */
void arrm_was(void);                                    /* before a change: the timeline kept as it is */
void arrm_quiet(void);
void arrm_blink(int row, int at, int len);
void arrm_dash(int at);
void arrm_slide(int at, int by, int rows);
void arrm_diff(int undo);
void arrm_show(const char *what, const char *who);
int arr_undo(int redo);
int arrm_cmd(const fd_cmd *k);                          /* (ctl_arri.c) sent as it is; refused in the engine's words: 0 */
int arrm_step(int i);
int arrm_step_up(int i);
int arrm_wheel(int d);
int arrm_back(void);
void arrm_off(void);
void arrm_tick(void);
int arrm_items(int row, arr_vi *o, int n, int max);
int c_arr_hands(void);                                  /* something with a place of its own on the screen is held: the view does not run after the playhead */
int c_arr_step16(int i);                                /* (ctl_arr.c) a step's place, in sixteenths */
/* ctl_arrn.c: RENDER (805) */
void arrn_open(void);
int arrn_wheel(int d);
int arrn_press(void);
int arrn_back(void);
void arrn_asked(int ok, const char *err);
int arrn_busy(void);                                    /* 1: it plays and is recorded: every other control waits */
void arrn_tick(void);
/* ctl_arrl.c: the arranger's lanes (623) */
void arr_place_card(int p16, char *out, int cap);       /* (ctl_arr.c: places and lengths, in bars and beats or in seconds) */
void arr_place_say(int p16, char *out, int cap);
void arr_bar_say(int p16, char *out, int cap);
void arr_len_card(int n16, char *out, int cap);
void arr_len_say(int n16, char *out, int cap);
void arr_name_say(const char *nm, char *out, int cap);   /* SUB 1 -> Sub 1 */
int arrr_record(void);                                  /* ctl_arrr.c: Record from the arranger (624) */
int arrr_play(void);
void arrr_tick(void);
void arrr_sound_begun(void);
int rec_track_in(int t);
int arri_list_time(int i);
int arri_list_bars(void);                               /* the song's list on ADD BARS 1, on CUT BARS -1 */
int arri_list_opens(int i);
int arri_list_render(void);                             /* RENDER's row in the song's list */
void arri_list_say(void);
void arrl_words(char *out, int cap);
void arrl_open(void);
int arrl_back(void);
void arrl_wheel(int d);
int arrl_press(void);
int arrl_step(int i);
void arrl_step_up(int i);
void arrl_pad(int pad, int vel);
void arrl_pad_up(int pad);
void arrl_knob_touch(int i, int on);
void arrl_knob(int i, int d);

#endif
