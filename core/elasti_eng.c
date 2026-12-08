/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* Elasticat's sound engine (docs/M0-AUDIT.md 103), built as one piece with one track to an engine. Its files are in
 * third_party/elasticat as Elasticat FM-1 has them, but for a licence line and the guard that lets EC_TRACKS be set. */
#define EC_TRACKS 1
#include "third_party/elasticat/ec_dsp.c"
#include "third_party/elasticat/ec_reader.c"
#include "third_party/elasticat/ec_grains.c"
#include "third_party/elasticat/ec_chop.c"
#define pitch_ratio ec_w3_pitch_ratio      /* two files each have their own of these names */
#include "third_party/elasticat/ec_warp3.c"
#undef pitch_ratio
#include "third_party/elasticat/ec_stretch.c"      /* the fourteenth warp: this engine's own, not Elasticat's */
#include "third_party/elasticat/ec_fft.c"
#include "third_party/elasticat/ec_voices.c"
#include "third_party/elasticat/ec_filter.c"
#include "third_party/elasticat/ec_env.c"
#define bpf_tick ec_fx_bpf_tick
#include "third_party/elasticat/ec_fx.c"
#undef bpf_tick
#include "third_party/elasticat/ec_mod.c"
#include "third_party/elasticat/ec_click.c"
#include "third_party/elasticat/ec_load.c"
