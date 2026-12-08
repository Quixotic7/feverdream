/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* JUNE, the six-voice DCO synth (docs/DEVICES-PLAN.md 5.1): its values by id, and what each one's 0..1 means. The
 * ranges are here so the engine (june.c), its description (devices.c) and its presets read them from one place. */
#ifndef FD_JUNE_H
#define FD_JUNE_H

enum { JU_LRATE, JU_LDELAY, JU_RANGE, JU_DLFO, JU_PWM, JU_PWMBY, JU_PULSE, JU_SAW, JU_SUB, JU_NOISE, JU_HPF,
       JU_FREQ, JU_RES, JU_FENV, JU_FLFO, JU_KEY, JU_VCABY, JU_LEVEL, JU_A, JU_D, JU_S, JU_R, JU_CHORUS, JU_HISS,
       JU_ASSIGN, JU_PORTA, JU_BEND, JU_BENDF, JU_MODLFO, JU_VEL, JU_FSTEP, JU_NP };       /* (FILTER STEPS last: a project from before it reads it as OFF, docs/DEVICES-PLAN.md 9.11) */
enum { JU_BY_LFO, JU_BY_ENV, JU_BY_MAN };              /* PWM BY */
enum { JU_CH_OFF, JU_CH_I, JU_CH_II, JU_CH_BOTH };     /* CHORUS */
enum { JU_POLY1, JU_POLY2, JU_UNISON };                /* ASSIGN */

#define JU_RATE_LO 0.1f         /* LFO RATE, Hz, by ratio */
#define JU_RATE_HI 30.0f
#define JU_DELAY_HI 3000.0f     /* LFO DELAY, ms, evenly from 0 */
#define JU_FREQ_LO 20.0f        /* FREQ, Hz, by ratio */
#define JU_FREQ_HI 40000.0f /* (its top lets the filter out of the audio band: 7.6 item 5) */
#define JU_A_LO 1.5f            /* the envelope's times, ms, by ratio */
#define JU_A_HI 3000.0f
#define JU_DR_HI 12000.0f
#define JU_PORTA_LO 5.0f        /* PORTA, ms, by ratio; 0 is OFF */
#define JU_PORTA_HI 3000.0f
#define JU_LEVEL_DB 12.0f       /* LEVEL, -12 to 12 dB */

const char *ju_preset_name(int i);
int ju_preset_n(void);
void ju_preset(int i, float *v);                       /* preset i into v, JU_NP values as a track keeps them */
void ju_bind(void *state, int t);                      /* dsp.c: whose hand it reads (the pitch wheel, the mod wheel, pressure) */

#endif
