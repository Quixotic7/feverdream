/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* Elasticat FM-1's effect machines as effects of this engine's (docs/M0-AUDIT.md 103): one machine to one kind of
 * effect, seventeen of them (all but NONE). Each has the machine's own values in Elasticat's order, and a MIX. */
#ifndef FD_ELASTI_FX_H
#define FD_ELASTI_FX_H

#include "core.h"
#include "device.h"

#define ECF_N 17
#define ECF_GRAV_SHORT 0.25f    /* BLACKHOLE's GRAVITY: its lowest quarter is the short end (elasti_fx.c; an old project's, core/store.c) */
/* in the order of Elasticat's machines: DELAY, REVERB, LOFI, COMP, DESTROY, ECHO, BLACKHOLE, CHORUS, FLANGER, PHASER,
 * DJ EQ, DUCK, TAPE ECHO, CASSETTE, MOTION, RINGS, LIMIT */
extern const fd_dev ECF_DEV[ECF_N];
extern const fd_fxclass ECF_CLASS[ECF_N];
/* TAPE ECHO's loop gain at FEEDBACK and SAT (0..1 as kept): over 1 its echoes grow each time round (elasti_fx.c) */
float ecf_tape_loop(float fdbk, float sat);
/* DUCK's key's level now, 0..1 (a slow envelope: up in 2 ms, down in 100 ms), from its state (core/fx.c x_fx_view) */
float ecf_key_level(const void *state);

#endif
