/* SPDX-License-Identifier: MPL-2.0 */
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
float *w_live(int t, int c);            /* thirty-two numbers */
uint8_t *w_wave(int t, int c);          /* 4 + 128 bytes */
const char *w_cmds(void);
uint8_t *w_lanes(int t, int c);         /* sixteen lanes of eight bytes */
const char *w_fninfo(void);
const char *w_keynames(void);
int w_seqof(int t);
const float *w_tumble(int t);           /* 2 + 12 * 4 numbers */
const float *w_multi(int t);            /* 24 numbers: MULTI's picture */
const float *w_elasti(int t);           /* 62 numbers: ELASTICAT's (elasti.h, EL_VIEW) */
int w_tele(int t, int c, int from, int to, float load, uint8_t *out, int cap);    /* all of the above for one track and clip, as bytes */
float *w_insgr(int t);                  /* FD_NINS numbers */

#endif
