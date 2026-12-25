/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* What a client is shown that is not the project itself: see view.c. */
#ifndef FD_VIEW_H
#define FD_VIEW_H

#include <stdint.h>

#define FD_EXPORT __attribute__((used, visibility("default")))

float w_get(int t, int dv, int id);
float *w_state(void);                   /* 176 numbers: the transport, then twenty a track */
const char *w_catalog(void);            /* every kind of device, as JSON */
int w_cataloglen(void);
void w_catalog_reset(void);
const char *w_partext(int type, int id, float v);
const char *w_trignames(void);
float *w_scope(int t);                  /* FD_SCOPE samples; track FD_NT is the master */
const float *w_rtl(void);              /* four numbers: notes being recorded onto the timeline (721) */
float *w_live(int t, int c);            /* thirty-six numbers */
uint8_t *w_wave(int t, int c);          /* 4 + 128 bytes */
uint8_t *w_peaks(int t, int c);         /* 4 + 128 bytes: any audio clip's (551) */
int w_peaks_part(int t, int c, int first, int n, uint8_t *out);
const char *w_cmds(void);
uint8_t *w_lanes(int t, int c);         /* sixteen lanes of eight bytes */
const char *w_fninfo(void);
const char *w_keynames(void);
int w_seqof(int t);
const float *w_tumble(int t);           /* 2 + 12 * 4 numbers */
const float *w_multi(int t);            /* 24 numbers: MULTI's picture */
const int32_t *w_zones(int t);          /* 5 numbers: ZONES' picture, and how many times a zone has begun */
const uint8_t *w_zview(int t);
const uint8_t *w_shapehere(int t);     /* what a note's shape does on the track: three bytes (809) */
const uint8_t *w_modview(int t);       /* what each of its modulators is doing: FD_MOVIEW bytes a slot (core.h, mods_view) */         /* what each of its MIDI effects that plays by itself is doing: FD_ZVIEW bytes a place */
const uint8_t *w_monitor(int t);       /* the MONITORs of a track's MIDI effects: a byte of places, then FD_ZMON bytes each */
const uint32_t *w_now(int t);           /* FD_NOWV words: what is played on its devices (core.h, d_now_view) */
const float *w_elasti(int t);           /* 62 numbers: ELASTICAT's (elasti.h, EL_VIEW) */
int w_tele(int t, int c, int from, int to, float load, uint8_t *out, int cap);    /* all of the above for one track and clip, as bytes */
int w_tele_fx(int t, int nfx, const int *slot, const int *n, uint8_t *out, int cap);     /* .. then the effects' pictures the page has on its screen */
float *w_insgr(int t);                  /* FD_NINS numbers */

#endif
