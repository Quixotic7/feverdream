/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* BRACKISH on the Move's screen, in one ink (brackish_pic.c, docs/BRACKISH-SPEC.md 7) */
#ifndef FD_BRACKISH_PIC_H
#define FD_BRACKISH_PIC_H
#include "gfx.h"

void bk_ink(gfx *s, const float *v, int x, int y, int w, int h, int H, double t);      /* the tank in front of BK_SLOT's numbers v, in a place w by h; H its height at rest; t seconds */
void bk_beast(gfx *s, int kind, int y, int h, double t);     /* a creature (CREATURE's value, 1..9) as large as the screen lets it be, across the whole width */
void bk_die(gfx *s, int x, int y, int n);               /* a die from the front, in a place 32 by 32, its face n 1..6 */
void bk_back(gfx *s, int x, int y);                     /* an arrow back, in a place 32 by 32 */
#endif
