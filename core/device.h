/* SPDX-License-Identifier: MPL-2.0 */
/* The device interface, draft 0: effects (docs/M0-AUDIT.md 22).
 *
 * This is what a kind of effect is to the engine, and all it is: a block of state of a known size, and a few calls
 * that are handed that state. An effect so written knows nothing of tracks, projects, files or threads, and the
 * engine knows nothing of what is inside it. Every built-in effect is written to this (core/fx.c), which is the
 * test of it: the day an effect made elsewhere is loaded, it is given the same calls and nothing more.
 *
 * It is a draft. It will change before anything outside the engine is asked to keep to it: instruments and
 * sequencers are not in it yet, nor is a way to load one from a file.
 *
 * The rules a kind of effect keeps:
 *   - Its state is plain memory. All zeros is a fresh one: the engine makes one by clearing it, and never calls a
 *     constructor. It holds no pointer to anything that must be freed.
 *   - process is called by the thread that makes the sound. It takes no lock, takes no memory, reads no file, and
 *     returns after an amount of work that depends only on n.
 *   - It is told nothing of where it sits. Its values come in as a row of numbers, by the ids its table gives them
 *     (core.h, fd_param): 0..1 for a continuous one, the choice's number for the rest. */
#ifndef FD_DEVICE_H
#define FD_DEVICE_H

#include <stdint.h>

#define FD_DEVICE_API 0
#define FD_NVAL 16              /* the most values one device has */

typedef struct {
    float rate;                 /* frames a second */
    float bpm;                  /* the tempo now */
    double beats;               /* the clock at this stretch's first frame, in quarter notes since play began */
    int wet_only;               /* it sits on a return: give back only what it makes of the sound, not the sound it was given */
} fd_fxctx;

typedef struct fd_fxclass {
    uint16_t type;              /* its kind (core.h, DT_*) */
    uint32_t state_size;        /* bytes of state one of it needs */
    /* n frames, left and right, changed where they lie. v: its values, FD_NVAL of them */
    void (*process)(void *state, const float *v, const fd_fxctx *x, float *l, float *r, int n);
    /* 0, or: what it would show of itself, 0..1 (how much a compressor lets through, how far a gate is open) */
    float (*meter)(const void *state);
} fd_fxclass;

#endif
