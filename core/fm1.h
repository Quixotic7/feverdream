/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* The FM-1 as a control surface (docs/mockups/fm1, the owner's decisions of 12 December 2026): an M-VAVE FM-1 running
 * RemoteFM1's Wi-Fi firmware, its keys, buttons and knobs playing Fever Dream, and Fever Dream's own views drawn on
 * its 240 x 240 screen in the page's look. Optional: nothing here runs until a host links an FM-1.
 *
 * The core's part knows nothing of the wire. A host (plat/fm1/fm1link.c on the Move) gives it the panel's events
 * and takes the screen, the lights and the words, all under the engine's lock (fd_fm1 in app.c). */
#ifndef FD_FM1_H
#define FD_FM1_H

#include <stdint.h>

#define FM1_W 240
#define FM1_H 240
#define FM1_NLED 41                     /* buttons 0..13, then keys 0..26 (the panel's matrix ids) */

/* The FM-1's screen gets more contrast than the page (the owner, 13 December 2026: its LCD lifts the darks): each of
 * red, green and blue under FM1_LO goes black, over FM1_HI white, a straight line between. The two numbers are the
 * ones to tune on the unit. FM1_RGB is a page colour (0xRRGGBB) as the FM-1 shows it, in RGB565 */
#define FM1_LO 20
#define FM1_HI 232
#define FM1_CV(v) ((v) <= FM1_LO ? 0 : (v) >= FM1_HI ? 255 : ((v) - FM1_LO) * 255 / (FM1_HI - FM1_LO))
#define FM1_RGB(h) ((uint16_t)((FM1_CV(((h) >> 16) & 255) >> 3) << 11 | (FM1_CV(((h) >> 8) & 255) >> 2) << 5 | (FM1_CV((h) & 255) >> 3)))

/* the FM-1's buttons, by the panel's numbers (RemoteFM1 docs/PROTOCOL.md section 4) */
enum { FM1_B_OCTDN, FM1_B_OCTUP, FM1_B_FX, FM1_B_SEL, FM1_B_ENV, FM1_B_LFO, FM1_B_EDIT, FM1_B_GLO, FM1_B_HOME,
       FM1_B_SAVE, FM1_B_ARP, FM1_B_SEQ, FM1_B_PLAY, FM1_B_REC, FM1_NB };
/* its encoders, by the panel's numbers */
enum { FM1_E_SELECT, FM1_E_ALGO, FM1_E_K1, FM1_E_K2, FM1_E_K3, FM1_E_K4, FM1_E_PRESETS, FM1_NE };
/* its lights' levels */
enum { FM1_LED_OFF, FM1_LED_FAINT, FM1_LED_DIM, FM1_LED_MID, FM1_LED_LIT };

typedef enum { FM1_EV_KEY, FM1_EV_PRESSURE, FM1_EV_BUTTON, FM1_EV_ENCODER, FM1_EV_MASTER } fm1_ev_kind;
typedef struct {
    uint8_t kind, id, down;
    int16_t value;                      /* key: velocity 1..127; pressure 0..127; encoder: detents; master 0..1023 */
} fm1_ev;

/* the views, in the owner's map (HOME: TRACK, KEYS; SEQ: STEPS, SESSION; EDIT: MIX; SAVE: BROWSE; ARP: TRANSPORT) */
enum { FM1_V_TRACK, FM1_V_KEYS, FM1_V_STEPS, FM1_V_SESSION, FM1_V_MIX, FM1_V_BROWSE, FM1_V_TRANSPORT, FM1_V_FX, FM1_NV };

/* the core's side: under the engine's lock */
void fm1_linked(int on);                                /* an FM-1 came (1) or went (0): it says so; going lets go of everything held */
void fm1_event(const fm1_ev *e);
void fm1_draw(uint16_t *rgb565, uint32_t now);          /* the screen, FM1_W x FM1_H (0: drawn, to be had by fm1_expand) */
void fm1_expand(uint16_t *rgb565);                      /* the screen last drawn, FM1_W x FM1_H: outside the lock */
void fm1_leds(uint8_t level[FM1_NLED], int *play_green);
int fm1_view(void);
const char *fm1_view_name(int v);

/* the host's side (app.c): everything at once under the lock. Returns 1 when the screen may have changed */
int fd_fm1(const fm1_ev *ev, int n, uint16_t *rgb565, uint8_t leds[FM1_NLED], int *play_green, uint32_t now_ms);
void fd_fm1_linked(int on);
int fd_fm1_wanted(void);                                /* the Settings row FM-1: 1 On, 0 Off (the default) */
void fd_fm1_midi_in(const uint8_t *b, int n);           /* the FM-1's MIDI jack: "FM-1 MIDI IN", heard only by a track that chose it */

#endif
