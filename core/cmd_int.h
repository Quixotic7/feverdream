/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* The command layer's own helpers, shared by its files (cmd.c, cmd_clip.c): not for anything outside core/cmd*.c */
#ifndef FD_CMD_INT_H
#define FD_CMD_INT_H

#include "cmd.h"
#include "core.h"

#define SXT(t) ((t) >= FD_NT && (t) < FD_NT + 3)       /* a strip (a return, the master), FD_NT + s: a track's clip commands reach its clips (255) */
fd_clip *cx_clip(int t, int c);                         /* a track's clip, or a strip's (SXCL) */
int cx_refuse(fd_reply *r, const char *why);            /* code 1 */
int cx_refuse_code(fd_reply *r, int code, const char *why);
const char *cx_name(void);                              /* the name the sender gave the command's step of undo, or 0 */
void cx_kept(int t, int c);                             /* clip c of track t was just kept for undo: its mark is the clip as kept */
void cx_sx_keep(const char *what, int s, int ci);       /* a strip's clip kept for undo, its own step */
void cx_mark(int t, int c);                             /* kept for undo if it changed since it was last kept */
void cx_touch_clip(int t, int c);
void cx_touch_track(int t);
void cx_touch_arr(int t);
void cx_touch_project(void);
int cx_clip_into(const fd_clip *src, int from, int t, int c, const fd_lkind *kl, const fd_lkind *km);
extern const char *const FD_AU_KIND, *const FD_AU_FROM;  /* the refusals of a clip that would cross between sound and notes (604) */
int cx_au_kind(int from, int to);                       /* 1: one of the two tracks is an audio track and the other is not */
int cx_au_ready(const fd_cmd *k, const void *blob, int nblob, fd_reply *r);      /* the sounds of the clips this command takes to another audio track: each has a place there (0: refused) */
void cx_held_new(int from, int n);                      /* CLIP_HOLD's copy (0, 1), the copied scene's or ARR_GROUP 3's are new ones: their sounds are in the places they name (640) */
int cx_held_dest(int i, int to);                        /* the au a clip pasted from copy i has on track `to`, where an undo moved its sound, between cx_au_ready and cx_au_bring; else -1 */
void cx_au_bring(void);                                 /* .. and is put in it; within the command's undo group, before its clips */
void cx_launch_at(int t, int c, int when);
void cx_rec_end_on(const fd_cmd *k);
int cx_clip_blank(const fd_clip *cl);                   /* a slot holding nothing a person made, its used mark aside (532, answer 12) */

int clip_move(const fd_cmd *k, fd_reply *r);           /* cmd_clip.c: CLIP_MOVE, CLIP_COPY, CLIP_HOLD, CLIP_PUT, CLIP_OP */
int clip_copy(const fd_cmd *k, fd_reply *r);
int clip_hold(const fd_cmd *k, fd_reply *r);
int clip_put(const fd_cmd *k, fd_reply *r);
int clip_op(const fd_cmd *k, fd_reply *r);
void clip_player_leave(int t, int c);                    /* clip c is gone from track (or strip) t: a wait on it dropped, the track stopped where it plays it (answer 4) */
int clip_chosen_after(int t, int c);                     /* the nearest clip above slot c, else below, else c (the owner's answer 3) */
void clip_chosen_set(int t, int c, int sel);             /* .. chosen; c itself kept a clip (used 1) */
void clip_held_forget(void);                            /* a new or opened project: no clip held */
int clip_held_t(void);                                  /* the track (or strip) the held clip was held from, -1 none */
int clip_held_au(int t);                                /* the sound place (one more) the clip held from track t plays, 0 none (390) */

#endif
