/* SPDX-License-Identifier: MPL-2.0 */
/* What a client is shown that is not the project itself: see view.c. */
#ifndef FD_VIEW_H
#define FD_VIEW_H

#include <stdint.h>

#define FD_EXPORT __attribute__((used, visibility("default")))

void w_lockstep(int c, int step);       /* which step's locks w_params shows for the chosen clip; -1: none */
float w_get(int t, int dv, int id);
float *w_state(void);                   /* 176 numbers: the transport, then twenty a track */
const char *w_params(int t, int dv);    /* a device's values, a line each */
const char *w_trignames(void);
const char *w_sound(int t);
float *w_scope(int t);                  /* FD_SCOPE samples; track FD_NT is the master */
float *w_live(int t);                   /* six numbers */
uint8_t *w_wave(int t);                 /* 4 + 128 bytes */
const char *w_cmds(void);
uint8_t *w_lanes(int t, int c);         /* sixteen lanes of eight bytes */
const char *w_fninfo(void);
const char *w_keynames(void);
int w_seqof(int t);
float *w_insgr(int t);                  /* FD_NINS numbers */

#endif
