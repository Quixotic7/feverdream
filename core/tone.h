/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* FM TONE as an instrument of this engine's (docs/M0-AUDIT.md 102): FIZZ's four-operator FM voice, its own files
 * unchanged in third_party/fmtone. tone.c is what stands between: the values, the voices, the sounds. */
#ifndef FD_TONE_H
#define FD_TONE_H

#include <stdint.h>

#define TN_NP 115               /* its values: FM TONE's patch, value for value (quad_voice.h, QD_QP_*) */
#define TN_RB1 3                /* RATIO B is one value to the hand, as in FIZZ: B1's step times nineteen and B2's, B2 the fast hand (docs/M0-AUDIT.md 105) */
#define TN_RB2 71
#define TN_BLOB 128             /* a sound as FIZZ packs it */

struct fd_inclass;
struct fd_param_s;
extern const struct fd_inclass E_TONE;

void tn_setup(void);                            /* once, before anything asks: the values are described from the engine's own tables */
int tn_moved(const void *state, uint8_t *id, float *v, int cap);    /* what its LFOs make of the values they move, now */
int tn_preset_n(void);                          /* INIT and FIZZ's sixteen factory sounds, then a FIZZ library's (tone_fizz.h) */
const char *tn_preset_tag(int i);               /* what kind of sound: "DRUMS", "BASS"..., "" where it has none */
const char *tn_preset_name(int i);
void tn_preset(int i, float *v);                /* a factory sound as this engine keeps values: TN_NP of them */
int tn_from_blob(const uint8_t *b, int n, float *v);    /* a sound FIZZ packed (96 or 128 bytes): 1 taken, 0 not one */
void tn_to_blob(const float *v, uint8_t *b);            /* TN_BLOB bytes */
int tn_raw(int id, float v);                    /* a value as the engine counts it */
/* FM TONE's routing for a picture: algorithm a (1..8): each operator's modulators as bits (C A B1 B2), which one feeds
 * itself, and which are heard on each side of MIX */
void tn_algo(int a, uint8_t mod4[4], int *fb, int *outx, int *outy);

#endif
