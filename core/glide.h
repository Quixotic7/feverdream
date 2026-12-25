/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* The notes that bend and press as they sound (docs/M0-AUDIT.md 809). core/shape.c has a note's shape and its line; this
 * is its sounding: sixteen places a track in the notes' row (device.h, FD_NEACH: FD_SEQCH on), one for each shaped note.
 *
 * A note with TO NEXT ends where it lands and not after its length: its place owns its end. Where it can carry on it is
 * in the air from its start: it has left its pitch, so that another note may be struck there, and only its place knows
 * it (key: what the instrument was struck at). Landed, it is a note of its new pitch like any other, on its old key. */
#ifndef FD_GLIDE_H
#define FD_GLIDE_H
#include <stdint.h>

/* a note as the queue gives it. wp: its pitch in the clip. next: it goes to the note of pitch tw on step ts, which will
 * sound at pitch to, and lands at tick land. own: it has the track's shape for new notes (TUMBLE's strikes) */
typedef struct { int64_t tick, land; int32_t len; int16_t step, ts; int8_t clip; uint8_t pitch, wp, tw, to, next, own, vel; } gl_note;

extern uint8_t gl_on[];                                 /* a track: how many of its places hold a note. 0: nothing here need be asked */
extern uint8_t gl_air[];                                /* .. and how many of those are in the air */
int gl_begin(int t, const gl_note *n, int64_t now);     /* a shaped note is about to be struck: its place, where its line is then (at its start, but for one struck again: q_again); 0 none */
void gl_begun(int t, int ch, const gl_note *n, int far);        /* .. and has been. Where nothing stands in the way (m_way_why; far: another track plays it too) it goes on into the next chord */
void gl_again(int t, const gl_note *n);                 /* a clip's note is about to be struck: what still glides from the same one, or holds its pitch, ends */
int gl_due(int t, int clip, int step);                  /* a note in the air is on its way to that step */
int gl_land(int t, const gl_note *n, int own, unsigned fars, int out);        /* what glides to this note lands. 1: one goes on as it, so it is not struck */
void gl_lose(int t, const gl_note *n);                  /* .. it is not to sound: they end */
int gl_from(int t, int clip, int step);                 /* a note that goes to the next one was struck on that step, and sounds */
int gl_comes(int t, const gl_note *n);                  /* .. the key of one in the air that will; -1 none */
void gl_drop(int t, int (*stays)(int t, int pitch, int64_t end));       /* every note that goes to the next ends now, where it is, but those that stay (q_let_go) */
void gl_end(int t, int pitch, int whole);               /* the clip's note of that pitch ends (whole: after its length): its line stays where it ends */
void gl_run(int64_t from, double now, int frames);      /* a stretch: every line to where it is at its end. from: the tick it ends at */
void gl_cut(int t);                                     /* the track's notes are let go: what glides ends, and nothing here moves on */
void gl_rest(int t);                                    /* .. and is at rest, for who hears it out there; the row keeps it for what still rings */
int gl_key(int t, int pitch, int *ch);                  /* what to strike the instrument at for that pitch: another key where a note that came from there still holds it, */
void gl_unkey(int t, int ch);                           /* .. with a place for the difference, which is given back here */
float gl_top(int t);                                    /* the most any note in the air is pressed */
void gl_said(int t, uint8_t keys[16]);                  /* the keys an instrument sounds, a bit a key: turned into the pitches they are now */
void gl_init(void);

/* the queue's part (seq.c) and the far end's (midifx.c) */
int q_comes(int t, int clip, int step, int wp);         /* that note of the clip is in the queue, not started yet */
void q_cut(int t, int pitch);                           /* the clip's note of that pitch ends now, its end taken out of the queue */
void q_deliver(int t, int pitch, int key, int vel, int clip, int step, int slide, int own, unsigned fars, int out);
void z_on_at(int t, int pitch, int vel, int clip, int step, int slide, int own, unsigned fars, int out, int ch);        /* z_on for a clip's note that has a place */
int z_key(int t, int pitch);                            /* what the track's note of that pitch was struck at; -1 none sounds */
int z_taken(int t, int key, int but);                   /* a note that is on the ground holds that key, not counting the one of pitch `but` */
int z_up(int t, int pitch, int *own, int *out);         /* the note of that pitch leaves it: its key, and where it goes; -1 none */
void z_down(int t, const gl_note *n, int key, int own, int out, int vel);     /* .. and is this one now, as hard as it was struck (vel); one that sounds there ends */
void z_left(int t, int pitch);                          /* it is that pitch no more, told to the MIDI effects that only show what passes: once, before it is another or ends */
void z_away(int t, int pitch, int key, int own, int out);       /* a note in the air ends */
void z_seq_put(int t, unsigned which, const float b[], const float p[]);      /* its places' bends in semitones and pressures from now: of the sixteen, those with their bit in which */
void z_seq_rest(int t, int ch);                         /* .. told as at rest, the sound's own left as it is */
int d_held(int t, int key);                             /* the instrument still sounds the note it was struck at that key (dsp.c) */
void d_note_went(int t, int key, int pitch);            /* .. which is a note of this pitch now */
#endif
