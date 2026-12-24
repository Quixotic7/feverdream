/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* BAD RECEPTION on the Move's screen, in one ink (badrec_pic.c, docs/M0-AUDIT.md 808) */
#ifndef FD_BADREC_PIC_H
#define FD_BADREC_PIC_H
#include "gfx.h"

/* what a page of it is about, 128 by 33 from y down, out of RX_SLOT's numbers v (badrec.h, RXV_*). page 0: the dial, name whose station is nearest;
 * 1: the bar, whose tune over whose beat; 2: the air, t seconds */
void rx_ink(gfx *s, const float *v, int page, int y, const char *name, double t);
void rx_ink_bars(gfx *s, int x, int y, int n);          /* five bars of reception, n of them lit, 33 wide, up from y */
#endif
