/* SPDX-License-Identifier: MPL-2.0 */
/* Feverdream's sizes for FM TONE (docs/M0-AUDIT.md 102). FIZZ's own qd_config.h sets these for the FM-1; this file
 * stands in its place, so that FIZZ's files beside it (voice/, seq/qd_div.h) are here unchanged, but for two lines of
 * voice/quad/quad_ext.c (the comb's, below). A pool is one track's: eight voices, as FIZZ has. */
#pragma once
#include <stdint.h>

#define QD_HOST 1
#define QD_PROFILE_NAME "feverdream"
#define QD_TRACKS 1                     /* a pool here serves one track */
#define QD_XDATA(name)
#define QD_POOL_MAX 8
#define QD_POOL_DEFAULT 8
/* The comb filter's lines, one for each voice, and who has each. In FIZZ they are the program's, for its voices are there
 * as long as it is; a pool here goes when its track is given another instrument, and a list of voices kept anywhere
 * else would go on naming voices whose memory is another's by then. So they lie with the pool in the instrument's own
 * memory (core/tone.c), and the one whose voices are at work is set before they are */
#define QE_NCOMB QD_POOL_MAX
typedef struct { int16_t line[QE_NCOMB][1024]; void *by[QE_NCOMB]; } tn_comb;      /* (1024: QE_COMB_N) */
extern tn_comb *tn_comb_now;
#define qe_comb (tn_comb_now->line)
#define qe_comb_by (tn_comb_now->by)
