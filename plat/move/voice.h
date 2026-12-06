/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* The words, spoken (docs/DESIGN.md 3.4, docs/M0-AUDIT.md 34): Feverdream's link to Schwung's screen reader.
 *
 * Schwung speaks through `schwung-tts`, a program of its own (eSpeak NG or Flite) that Schwung's shim starts and that
 * leaves with its parent. A standalone tool has no shim: Move's software is stopped while it runs. So this does the
 * shim's part itself, through the same contract (Schwung's src/host/tts_shm.h, version 1):
 *
 *   - the shared memory /schwung-tts: a request block (the settings and the text to speak, a seqlock), the settings
 *     the sidecar read from disk, and a ring of sound (44.1 kHz, both sides, int16) the sidecar fills;
 *   - the sidecar /data/UserData/schwung/schwung-tts, started here as our child. It reads the player's settings
 *     (engine, speed, pitch, volume) and publishes them. Only those are ever restated, so nothing the player chose
 *     in Schwung is changed or saved;
 *   - the ring, mixed into the Move's output by the thread that makes the sound.
 *
 * Feverdream's own Speech setting (Off, On, Jog) says when words come: voice_open. Every request says "enabled",
 * whatever Schwung's own screen reader is set to; the sidecar then saves its screen_reader_state.txt as on, so that
 * file is put back as it was once the sidecar has acted, and again at the end.
 *
 * Words wait a moment before they are spoken, as Schwung's do (its Speak Delay, 300 ms unless set): a value (a
 * knob's reading: it has a colon) replaces the value still waiting; anything else is kept and joined to what waits.
 * A new utterance cuts the one still playing.
 *
 * This is RemoteFM1's announce.c (remoteFM14Move, MPL-2.0, the same owner's), without its firmwares' own words.
 *
 * THREADS: voice_start and voice_stop before and after the others; voice_open, voice_say and voice_tick on the
 * control thread; voice_mix on the thread that makes the sound (it takes no lock: the ring's two counters). */
#ifndef FD_VOICE_H
#define FD_VOICE_H
#include <stdint.h>

typedef struct {
    const char *sidecar;        /* 0: /data/UserData/schwung/schwung-tts */
    const char *shm;            /* 0: "/schwung-tts" (the sidecar's own name for it) */
    const char *config_dir;     /* 0: /data/UserData/schwung/config */
    void (*log)(const char *line);      /* 0: nothing is logged */
} voice_cfg;

int voice_start(const voice_cfg *cfg);  /* 1: the sidecar is started; 0: there is no voice here, and why is logged */
void voice_stop(void);                  /* the sidecar stopped, Schwung's own file put back */
/* words may be said now. Closing drops what waits and cuts off what is playing */
void voice_open(int open);
/* always: said even while closed (the Speech setting's own change is said in every mode) */
void voice_say(const char *text, int always);
void voice_tick(void);                  /* speaks what has waited long enough; watches the sidecar */
/* the sidecar's sound added to out (frames of both sides), at percent of its level (a silent test: 0) */
void voice_mix(int16_t *out, int frames, int percent);
/* for the checks: 1 once the sidecar has published its settings; utterances sent; the sidecar's count of those it has
 * acted on, less the count it began with; frames of speech taken from the ring; the loudest sample among them */
void voice_stats(int *ready, uint32_t *said, uint32_t *acked, uint32_t *mixed, int *peak);

#endif
