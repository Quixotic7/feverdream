/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* FM TONE's voice, as FIZZ has it (docs/M0-AUDIT.md 102): built from here so that the engine's builds, which take
 * every .c file of this folder, take it too. Nothing of it is changed but where the comb's lines lie (qd_config.h). */
#include "third_party/fmtone/voice/quad/quad_voice.c"

_Static_assert(sizeof(qe_comb[0]) == QE_COMB_N * sizeof(int16_t), "qd_config.h's lines are as long as quad_ext.c reads them");
