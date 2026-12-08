#!/usr/bin/env bash
# SPDX-License-Identifier: MPL-2.0
# This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
# distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
# The block-time benchmark on the Move itself (ableton@move.local, or $MOVE): copies build/move/fd-bench to the unit,
# runs it, prints what it measured and takes the file away again. It makes no sound and does not take the Move from
# its own software, which keeps running, so the figures include whatever that was doing: read the load line.
#   scripts/bench-move.sh [SECONDS] [extra fd-bench options, e.g. --core 3]
set -euo pipefail
DIR="$(cd "$(dirname "$0")/.." && pwd)"
HOST="${MOVE:-ableton@move.local}"
DEST=/data/UserData/feverdream-bench
SECS="${1:-20}"
shift || true
SSH=(ssh -o BatchMode=yes -o ConnectTimeout=8 -o LogLevel=ERROR)
[[ -x "$DIR/build/move/fd-bench" ]] || { echo "ERROR: run make bench-move first" >&2; exit 1; }
"${SSH[@]}" "$HOST" "mkdir -p $DEST"
scp -q -o BatchMode=yes -o LogLevel=ERROR "$DIR/build/move/fd-bench" "$HOST:$DEST/fd-bench"
"${SSH[@]}" "$HOST" "cd $DEST && chmod 755 fd-bench && echo \"load before: \$(cat /proc/loadavg)\" \
    && ./fd-bench --seconds $SECS $* && ./fd-bench --seconds $SECS --ftz $* | tail -n +3 \
    && echo \"load after:  \$(cat /proc/loadavg)\"; rm -rf $DEST"
