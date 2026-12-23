#!/usr/bin/env bash
# SPDX-License-Identifier: MPL-2.0
# This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
# distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
# The built module onto the Move (ableton@move.local, or $MOVE): a running Feverdream is stopped first (Move comes
# back), every file goes up under a temporary name and is moved into place (never written over a file in use).
#   scripts/deploy.sh            copy only
#   scripts/deploy.sh --launch   .. and start it (Move's own software stops until you leave it)
#   scripts/deploy.sh --test [PERCENT]   .. started with the test hook on (scripts/unit.sh). A test is SILENT unless
#                                PERCENT (1..100) of the output is asked for: the speaker is loud; keep it at 10 or less
#   scripts/deploy.sh --leave    copies nothing: the test hook cleared and the installed one started plainly, at full
#                                output, then checked. THE LAST STEP AFTER ANY --test RUN: a build left for the owner is
#                                never left in test mode (silent on the speaker, the headphones and the page's stream)
#   scripts/deploy.sh --status   changes nothing: says whether it runs and whether in test mode; fails if in test mode
set -euo pipefail
DIR="$(cd "$(dirname "$0")/.." && pwd)"
HOST="${MOVE:-ableton@move.local}"
DEST=/data/UserData/schwung/modules/tools/feverdream
SSH="ssh -o BatchMode=yes -o ConnectTimeout=8 -o LogLevel=ERROR"
LOG=/data/UserData/schwung/feverdream-host.log      # module/standalone writes it afresh at each launch
# Is the one running now plain? Its log is that launch's own, so "test hook: on" in it means this run is in test mode,
# unless the player turned it off since (settings, SOUND: "test hook: off" follows it)
left_plain() {
    local run hook file
    read -r run hook file < <($SSH "$HOST" "pidof feverdream-host >/dev/null && echo running || echo stopped; n=\$(grep -c 'test hook: on' $LOG 2>/dev/null); f=\$(grep -c 'test hook: off' $LOG 2>/dev/null); echo \$(( \${n:-0} - \${f:-0} )); [ -e /dev/shm/fd-test ] && echo yes || echo no" | tr "\n" " ")
    if [[ "$run" != running ]]; then
        echo "deploy: Feverdream is not running on the Move"
        return 2
    fi
    if [[ "$hook" != 0 ]]; then
        echo "" >&2
        echo "  ****************************************************************************" >&2
        echo "  *  FEVERDREAM ON THE MOVE IS IN TEST MODE: its log shows \"test hook: on\"." >&2
        echo "  *  It is silent (or at the test percent) on the speaker, headphones and stream." >&2
        echo "  *  Never leave it so for the owner. Last step:  scripts/deploy.sh --leave" >&2
        echo "  ****************************************************************************" >&2
        return 1
    fi
    echo "deploy: Feverdream runs plainly on the Move: its log shows no \"test hook: on\""
    [[ "$file" == yes ]] && echo "deploy: but /dev/shm/fd-test is there, so the next launch would be a test"
    return 0
}
if [[ "${1:-}" == --status ]]; then
    left_plain && exit 0 || exit $?
fi
if [[ "${1:-}" != --leave ]]; then
    [[ -x "$DIR/dist/feverdream/feverdream-host" ]] || { echo "ERROR: run make package first" >&2; exit 1; }
fi
# Starting Feverdream takes the Move's surface and sound. If another standalone tool has them (its process holds the
# SPI device), starting ours on top of it disturbs whoever is playing it: refuse, unless told to go ahead.
if [[ "${1:-}" == --launch || "${1:-}" == --test || "${1:-}" == --leave ]] && [[ "${FD_FORCE:-}" != 1 ]]; then
    BUSY="$($SSH "$HOST" 'for p in /proc/[0-9]*; do if ls -l $p/fd 2>/dev/null | grep -q ablspi; then cat $p/comm; fi; done 2>/dev/null | sort -u | grep -- "-host$" | grep -v "^feverdream-host$" | tr "\n" " "' || true)"
    if [[ -n "${BUSY// /}" ]]; then
        echo "ERROR: another standalone tool is running on the Move: $BUSY" >&2
        echo "       Leave it first (or run with FD_FORCE=1 to start Feverdream anyway). Nothing was copied or started." >&2
        exit 1
    fi
fi
STOP='P=$(pidof feverdream-host); if [ -n "$P" ]; then kill -TERM $P; n=0; while [ $n -lt 40 ] && pidof feverdream-host >/dev/null; do sleep 0.25; n=$((n+1)); done; sleep 8; echo "deploy: stopped the running one"; fi'
if [[ "${1:-}" == --leave ]]; then
    $SSH "$HOST" "$STOP; rm -f /dev/shm/fd-test /dev/shm/fd-cmd /dev/shm/fd-state /dev/shm/fd-lock; /data/UserData/schwung/launch-standalone.sh $DEST/standalone; sleep 9"
    left_plain && exit 0 || exit $?
fi
$SSH "$HOST" "$STOP; mkdir -p $DEST"
for f in feverdream-host feverdream-heal standalone module.json LICENSE THIRD_PARTY_LICENSES.md CONTENT-LICENSE.md SOURCE.md intro.fdl; do
    [[ -f "$DIR/dist/feverdream/$f" ]] || continue
    scp -q -o BatchMode=yes -o LogLevel=ERROR "$DIR/dist/feverdream/$f" "$HOST:$DEST/.$f.new"
    $SSH "$HOST" "mv '$DEST/.$f.new' '$DEST/$f'"
done
# the page: the whole folder as one archive, unpacked beside the old one and moved into place
COPYFILE_DISABLE=1 tar -C "$DIR/dist/feverdream" -czf - web | $SSH "$HOST" "rm -rf '$DEST/.web.new' && mkdir -p '$DEST/.web.new' && tar -xzf - -C '$DEST/.web.new' && rm -rf '$DEST/web' && mv '$DEST/.web.new/web' '$DEST/web' && rmdir '$DEST/.web.new'"
$SSH "$HOST" "chmod 755 $DEST/feverdream-host $DEST/feverdream-heal $DEST/standalone; rm -f /dev/shm/fd-test"
echo "deploy: copied to $HOST:$DEST"
MODE="${1:-}"
VOL="${2:-0}"
[[ "$VOL" =~ ^[0-9]+$ ]] || { echo "ERROR: the test volume is a percent, 0..100" >&2; exit 1; }
[[ "$MODE" == --test ]] && $SSH "$HOST" "echo $VOL >/dev/shm/fd-test"
if [[ "$MODE" == --test || "$MODE" == --launch ]]; then
    $SSH "$HOST" "/data/UserData/schwung/launch-standalone.sh $DEST/standalone; sleep 9; cat $LOG; pidof feverdream-host >/dev/null && echo 'deploy: running' || echo 'deploy: NOT running'"
    left_plain || true                                  # a test run says, loudly, that it must not be left so
fi
