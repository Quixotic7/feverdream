/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
#include "badrec.h"
#include "core.h"
unsigned rx_all;
int rx_is_to(int t, int k) { return k == t ? RXS_SELF : RXS_LIVE; }
int rx_why_not(int t, int k) { (void)t, (void)k; return RXW_OFF; }
int rx_bar(int k, float *v, float *p) { (void)k, (void)v, (void)p; return 0; }
