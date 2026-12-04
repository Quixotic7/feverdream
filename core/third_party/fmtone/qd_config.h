/* SPDX-License-Identifier: MPL-2.0 */
/* Feverdream's sizes for FM TONE (docs/M0-AUDIT.md 102). FIZZ's own qd_config.h sets these for the FM-1; this file
 * stands in its place, so that FIZZ's files beside it (voice/, seq/qd_div.h) are here unchanged. A pool is one
 * track's: eight voices, as FIZZ has. The comb lines are shared by every pool: one for every voice of every track. */
#pragma once

#define QD_HOST 1
#define QD_PROFILE_NAME "feverdream"
#define QD_TRACKS 1                     /* a pool here serves one track */
#define QD_XDATA(name)
#define QD_POOL_MAX 8
#define QD_POOL_DEFAULT 8
#define QE_NCOMB 64
