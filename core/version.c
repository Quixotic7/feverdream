/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* What this build is (docs/DEVICES-PLAN.md 8): its version, and the commit it was made from. The Makefile hands the
 * commit to this file alone, so that a new commit makes only this file again. */
#include "core.h"

#ifndef FD_COMMIT
#define FD_COMMIT "unknown"
#endif
const char *fd_version(void) { return FD_VERSION; }
const char *fd_commit(void) { return FD_COMMIT; }
#ifndef FD_BETA
#define FD_BETA ""
#endif
const char *fd_beta(void) { return FD_BETA; }
